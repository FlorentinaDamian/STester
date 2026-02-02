#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <arpa/inet.h>
#include <string.h>
#include <stdlib.h>
#include <netdb.h>
#include <pthread.h>
#include <libpq-fe.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <ctype.h>
#define MAX_CLIENTS FD_SETSIZE
#define MAX_TESTE 64

#define PORT 2728
#define MAX_DB_CONN 10
extern int errno;
typedef struct ClientData {
    int stage;                
    char server_type[10];     
    char host[64];           
    int port; 
    char commands[512];      
    int fd;    
    char* results;          
    size_t results_size;     
    int ready_to_send;      
    int server_id; 
    int suite_id; 
    int rulare_id;
    int test_count; 
    int test_ids[MAX_TESTE];
} ClientData;
ClientData clients[MAX_CLIENTS];
typedef struct {
    PGconn* conn;
    int busy; 
} DBConnection;

DBConnection db_pool[MAX_DB_CONN];
pthread_mutex_t db_mutex = PTHREAD_MUTEX_INITIALIZER;
int client_count = 0;
const char* valid_ftp_commands = "USER,PASS,CWD,PORT,TYPE,MODE,RETR,ABOR,STOR,LIST,PWD,QUIT";
const char* valid_http_commands = "GET,POST,HEAD,OPTIONS";
const char* valid_smtp_commands ="HELO,EHLO,STARTTLS,MAIL FROM,RCPT TO,DATA,QUIT";
ClientData* get_client(int fd) {
    for(int i=0;i<client_count;i++)
        if(clients[i].fd == fd) 
            return &clients[i];
    if(client_count < MAX_CLIENTS) {
        clients[client_count].fd = fd;
        clients[client_count].stage = 0;
        return &clients[client_count++];
    }
    return NULL;
}
void init_db_pool() {
    for(int i=0;i<MAX_DB_CONN;i++){
        db_pool[i].conn = PQconnectdb("host=localhost port=5432 dbname=STester user=postgres password=Mihaela1");
        if(PQstatus(db_pool[i].conn) != CONNECTION_OK){
            fprintf(stderr, "Eroare conexiune DB: %s\n", PQerrorMessage(db_pool[i].conn));
            exit(1);
        }
        db_pool[i].busy = 0;
    }
}
PGconn* get_free_conn() {
    pthread_mutex_lock(&db_mutex);
    for(int i=0;i<MAX_DB_CONN;i++){
        if(!db_pool[i].busy){
            db_pool[i].busy = 1;
            pthread_mutex_unlock(&db_mutex);
            return db_pool[i].conn;
        }
    }
    pthread_mutex_unlock(&db_mutex);
    return NULL; 
}

void release_conn(PGconn* conn) {
    pthread_mutex_lock(&db_mutex);
    for(int i=0;i<MAX_DB_CONN;i++){
        if(db_pool[i].conn == conn){
            db_pool[i].busy = 0;
            break;
        }
    }
    pthread_mutex_unlock(&db_mutex);
}


char* conv_addr(struct sockaddr_in address) 
{ 
    static char str[25]; 
    char port[7]; 
    strcpy(str, inet_ntoa(address.sin_addr)); 
    sprintf(port, ":%d", ntohs(address.sin_port)); 
    strcat(str, port); 
    return str;
 }
void log_message(PGconn* conn, int rulare_id, const char* nivel, const char* mesaj) {
    const char* params[3];
    char id_buffer[16]; 
    sprintf(id_buffer, "%d",rulare_id);
    params[0] = id_buffer;
    params[1] = nivel;
    params[2] = mesaj;
    PGresult* res = PQexecParams(conn,
        "INSERT INTO loguri (rulare_id, nivel, mesaj) VALUES ($1::int, $2, $3);",
        3, NULL, params, NULL, NULL, 0
    );
    if(PQresultStatus(res) != PGRES_COMMAND_OK) {
        fprintf(stderr, "DB error la log: %s\n", PQerrorMessage(conn));
    }
    PQclear(res);
}
void* run_tests(void* p) {
    ClientData* c = (ClientData*)p;
    PGconn* conn = get_free_conn();
    if (!conn) 
    {
        c->ready_to_send = 1;
        return NULL;
    }
    char s[16];
    sprintf(s, "%d", c->suite_id);
    const char* pRun[1] = {s};
    PGresult* r = PQexecParams(conn, "INSERT INTO rulari (suite_id, start_time) VALUES ($1::int, NOW()) RETURNING id;", 1, NULL, pRun, NULL, NULL, 0);
    c->rulare_id = atoi(PQgetvalue(r, 0, 0));
    PQclear(r);
    log_message(conn, c->rulare_id, "INFO", "Pornire rulare teste");
    struct hostent* he = gethostbyname(c->host);
    if(!he) 
    { log_message(conn, c->rulare_id, "ERROR", "Host negasit"); release_conn(conn);
         c->ready_to_send = 1;
          return NULL;
         }
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(c->port);
    memcpy(&addr.sin_addr, he->h_addr_list[0], he->h_length);
    char commands_copy[512];
    strcpy(commands_copy, c->commands);
    char *saveptr, *cmd = strtok_r(commands_copy, ",", &saveptr);
    int test_idx = 0, sock = -1;
    SSL_CTX *ctx = NULL; 
    SSL *ssl = NULL; 
    int is_tls = 0;
    if (strcmp(c->server_type, "HTTP") != 0) {
        sock = socket(AF_INET, SOCK_STREAM, 0);
        if(connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            log_message(conn, c->rulare_id, "ERROR", "Conexiune refuzata");
            release_conn(conn);
             c->ready_to_send = 1;
              return NULL;
        }
        char banner[1024]; 
        memset(banner, 0, sizeof(banner));
        read(sock, banner, sizeof(banner)-1); 
    }
    while (cmd) {
        while (*cmd == ' ') cmd++; 
        if (strcmp(c->server_type, "HTTP") == 0) {
            sock = socket(AF_INET, SOCK_STREAM, 0);
            connect(sock, (struct sockaddr*)&addr, sizeof(addr));
        }
        struct timeval start, end;
        gettimeofday(&start, NULL);
        if (is_tls) {
            SSL_write(ssl, cmd, strlen(cmd)); 
            SSL_write(ssl, "\r\n", 2);
        } 
        else if (strcmp(c->server_type, "HTTP") == 0) {
            dprintf(sock, "%s / HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", cmd, c->host);
        } 
        else {
            dprintf(sock, "%s\r\n", cmd);
        }
        char resp[8192]; 
        memset(resp, 0, sizeof(resp));
        if (is_tls) {
            SSL_read(ssl, resp, sizeof(resp)-1);
        } else {
            fd_set rfds; 
            struct timeval tv = {3, 0};
            FD_ZERO(&rfds); 
            FD_SET(sock, &rfds);
            if(select(sock+1, &rfds, NULL, NULL, &tv) > 0) 
            read(sock, resp, sizeof(resp)-1);
        }
        gettimeofday(&end, NULL);
        long lat = (end.tv_sec - start.tv_sec) * 1000 + (end.tv_usec - start.tv_usec) / 1000;
        if (strcmp(c->server_type, "SMTP") == 0 && strstr(cmd, "STARTTLS") && !is_tls) {
            if (atoi(resp) == 220) {
                SSL_library_init();
                ctx = SSL_CTX_new(TLS_client_method());
                ssl = SSL_new(ctx);
                 SSL_set_fd(ssl, sock);
                if (SSL_connect(ssl) > 0) { 
                    is_tls = 1; 
                    log_message(conn, c->rulare_id, "INFO", "Tunel TLS stabilit"); 
                }
            }
        }
        int succes;
        int code = 0;
        if (strncmp(resp, "HTTP", 4) == 0) {
             char *space = strchr(resp, ' ');
        if (space) 
        code = atoi(space + 1);
        } else {
    code = atoi(resp);
    }
        if(code > 0 && code < 400)
        succes=1;
        else
        succes=0;
        char log_msg[512]; 
        sprintf(log_msg, "CMD: %s | RES: %.40s", cmd, resp);
        log_message(conn, c->rulare_id, succes ? "INFO" : "WARN", log_msg);
        if (test_idx < c->test_count) {
            char rid_s[16], tid_s[16], lat_s[16];
            sprintf(rid_s, "%d", c->rulare_id);
            sprintf(tid_s, "%d", c->test_ids[test_idx]);
            sprintf(lat_s, "%ld", lat);
            const char* pRes[5] = { rid_s, tid_s, succes ? "true" : "false", log_msg, lat_s };
            PQclear(PQexecParams(conn, "INSERT INTO rezultate (rulare_id, test_id, succes, mesaj, latenta_ms) VALUES ($1::int, $2::int, $3::boolean, $4, $5::int);", 5, NULL, pRes, NULL, NULL, 0));
        }
        if (strcmp(c->server_type, "HTTP") == 0)
         close(sock);
        cmd = strtok_r(NULL, ",", &saveptr);
        test_idx++;
    }
    if (is_tls)
     { 
        SSL_shutdown(ssl); 
        SSL_free(ssl); 
        SSL_CTX_free(ctx); 
    }
    if (sock != -1 && strcmp(c->server_type, "HTTP") != 0) 
    close(sock);
    log_message(conn, c->rulare_id, "INFO", "Rulare finalizata");
    release_conn(conn);
    c->ready_to_send = 1; 
    return NULL;
}
int citire(int sd, char raspuns[], int dim) {
    int n;
    if ((n = read(sd, raspuns, dim - 1)) < 0) {
        perror("[server] Eroare la read()");
        return n;
    }
    if (n == 0) return 0;

    raspuns[n] = '\0';
    if (n > 0 && (raspuns[n - 1] == '\n' || raspuns[n - 1] == '\r'))
        raspuns[n - 1] = '\0';
    return n;
}
void scriere(int sd, char msg[]) {
    int n = write(sd, msg, strlen(msg));
    if (n < 0) {
        perror("[client] Eroare la write()");
        return;
    }
}
int sayHello(int fd) {
    ClientData *c = get_client(fd);
    if(!c) 
        return 0;
    char msg[512];
    int bytes = citire(fd, msg, sizeof(msg));
    if (bytes <= 0) return 0;
    int len = strlen(msg);
    if(len > 0 && msg[len-1]=='\n')
        msg[len-1]='\0';
    if(strcmp(msg,"NEW_CONFIG")==0) {
        c->stage = 0;
        c->server_type[0] = '\0';
        c->host[0] = '\0';
        c->port = 0;
        c->commands[0] = '\0';
        scriere(fd,"READY\n");
        return 1;
    }
    if(strcmp(msg, "LISTA_RULARI") == 0) {
        PGconn* conn = get_free_conn();
        const char* query = 
            "SELECT r.id, r.start_time, s.host "
            "FROM rulari r "
            "JOIN suite_teste st ON r.suite_id = st.id "
            "JOIN servere s ON st.server_id = s.id "
            "ORDER BY r.start_time DESC;";
        PGresult* res = PQexec(conn, query);
        char lista[4096] = "ID | DATA | SERVER\n";
        for(int i = 0; i < PQntuples(res); i++) {
            char r[256];
            snprintf(r, sizeof(r), "[%s] %s | %s\n", 
                     PQgetvalue(res, i, 0), PQgetvalue(res, i, 1), PQgetvalue(res, i, 2));
            strcat(lista, r);
        }
        PQclear(res);
        release_conn(conn);
        scriere(fd, lista);
        c->stage = 20; 
        return 1;
    }
    if(strcmp(msg, "LISTEAZA_TESTE_DISPONIBILE") == 0) {
        PGconn* conn = get_free_conn();
        const char* query = 
            "SELECT t.id, s.host, t.tip "
            "FROM teste t "
            "JOIN suite_teste st ON t.suite_id = st.id "
            "JOIN servere s ON st.server_id = s.id "
            "ORDER BY t.id DESC;"; 
        PGresult* res = PQexec(conn, query);
        char lista[4096]; 
        memset(lista, 0, sizeof(lista));
        strcat(lista, "ID | SERVER | COMANDA\n");
        if (PQresultStatus(res) == PGRES_TUPLES_OK) {
            int rows = PQntuples(res);
            for(int i = 0; i < rows; i++) {
                char item[128];
                snprintf(item, sizeof(item), "[%s] %s -> %s\n", 
                         PQgetvalue(res, i, 0), PQgetvalue(res, i, 1), PQgetvalue(res, i, 2));
                strcat(lista, item);
            }
        }
        PQclear(res);
        release_conn(conn);
        scriere(fd, lista); 
        c->stage = 10;
        return 1;
        }
    if(c->stage==0) {
        if(strcmp(msg,"FTP")==0 || strcmp(msg,"HTTP")==0 || strcmp(msg,"SMTP")==0) {
            strncpy(c->server_type, msg, sizeof(c->server_type)-1);
            c->server_type[sizeof(c->server_type)-1]='\0';
            c->stage = 1;
            scriere(fd,"VALID\n");
        } else scriere(fd,"INVALID\n");
        return 1;
    }
    if(c->stage==1) {
        struct in_addr addr;
        struct hostent *h;
        if(inet_pton(AF_INET,msg,&addr)==1 || (h=gethostbyname(msg))!=NULL) {
            strncpy(c->host,msg,sizeof(c->host)-1);
            c->host[sizeof(c->host)-1]='\0';
            c->stage = 2;
            scriere(fd,"VALID\n");
        } 
        else 
        scriere(fd,"INVALID\n");
        return 1;
    }

    if(c->stage==2) {
        int p = atoi(msg);
        if(p>0 && p<=1000) {
            c->port = p;
            c->stage = 3;
            scriere(fd,"VALID\n");  
        } 
        else 
        scriere(fd,"INVALID\n");
        return 1;
    }
    if(c->stage==3) {
        if(strcmp(msg,"OK")==0) {
            const char* lista = NULL;
            if(strcmp(c->server_type,"FTP")==0) 
            lista = valid_ftp_commands;
            else if(strcmp(c->server_type,"HTTP")==0) 
            lista = valid_http_commands;
            else if(strcmp(c->server_type,"SMTP")==0) 
            lista = valid_smtp_commands;
            if(lista) {
                char lista_buffer[1024];
                snprintf(lista_buffer, sizeof(lista_buffer), "%s\n", lista);
                scriere(fd, lista_buffer);
            }
            c->stage = 4; 
        } 
        else 
        scriere(fd,"INVALID\n");
        return 1;
    }
    
    if(c->stage==4) {
        int all_valid = 1;
        char temp_cmds[512];
        strncpy(temp_cmds, msg, sizeof(temp_cmds)-1);
        char *token = strtok(temp_cmds, ",");
        while(token != NULL) {
            while(isspace(*token)) token++;
            int found = 0;
            const char* current_valid_list = NULL;
            if(strcmp(c->server_type, "SMTP") == 0) current_valid_list = valid_smtp_commands;
            else if(strcmp(c->server_type, "FTP") == 0) current_valid_list = valid_ftp_commands;
            else if(strcmp(c->server_type, "HTTP") == 0) current_valid_list = valid_http_commands;
            if(current_valid_list) {
                char list_copy[512];
                strcpy(list_copy, current_valid_list);
                char *v_cmd = strtok(list_copy, ",");
                while(v_cmd) {
                    if(strncasecmp(token, v_cmd, strlen(v_cmd)) == 0) {
                        found = 1;
                        break;
                    }
                    v_cmd = strtok(NULL, ",");
                }
            }
            if(!found) { all_valid = 0; break; }
            token = strtok(NULL, ",");
        }
        if(all_valid && strlen(msg) > 0) {
            strncpy(c->commands, msg, sizeof(c->commands)-1);
            c->stage = 5;
            scriere(fd, "VALID\n");
        } else {
            scriere(fd, "INVALID\n");
        }
        return 1;
    }
    if(c->stage==5) {
        if(c->commands[0] == '\0') {
            scriere(fd, "CONFIG_INVALID\n");
            c->stage = 4; 
        } else {
if(strcmp(msg,"DA")==0) {
char count_copy[512];
strcpy(count_copy, c->commands);
c->test_count = 0;
char *temp_tok = strtok(count_copy, ",");
while(temp_tok) {
    c->test_count++;
    temp_tok = strtok(NULL, ",");
}
    scriere(fd,"SALVATA\n");

    PGconn* conn = get_free_conn();
    if(conn) {
        char portStr[16];
        snprintf(portStr, sizeof(portStr), "%d", c->port);
        const char* paramValuesServer[3] = { c->host, portStr, c->server_type };
        PGresult* resServer = PQexecParams(conn,
            "INSERT INTO servere (host, port, tip) VALUES ($1, $2::int, $3) "
            "ON CONFLICT (host, port) DO UPDATE SET tip = EXCLUDED.tip RETURNING id;",
            3, NULL, paramValuesServer, NULL, NULL, 0
        );
        if(PQresultStatus(resServer) == PGRES_TUPLES_OK){
            c->server_id = atoi(PQgetvalue(resServer,0,0));
        } else {
            fprintf(stderr, "DB error server: %s\n", PQerrorMessage(conn));
        }
        PQclear(resServer);
        char server_id_str[16];
        snprintf(server_id_str, sizeof(server_id_str), "%d", c->server_id);
        const char* paramValuesSuite[1] = { server_id_str };
        PGresult* resSuite = PQexecParams(conn,
            "INSERT INTO suite_teste (server_id) VALUES ($1::int) RETURNING id;",
            1, NULL, paramValuesSuite, NULL, NULL, 0
        );
        if(PQresultStatus(resSuite) == PGRES_TUPLES_OK){
            c->suite_id = atoi(PQgetvalue(resSuite,0,0));
        } else {
            fprintf(stderr, "DB error suite: %s\n", PQerrorMessage(conn));
        }
        PQclear(resSuite);
        char commands_copy[512];
                strncpy(commands_copy, c->commands, sizeof(commands_copy)-1);
                c->test_count = 0;
                char* saveptr;
                char* token = strtok_r(commands_copy, ",", &saveptr);
                while (token && c->test_count < MAX_TESTE) {
                    while (isspace(*token)) token++;
                    char command_db[32];
                    memset(command_db, 0, sizeof(command_db));
                    if (strncasecmp(token, "MAIL FROM", 9) == 0) {
                        strcpy(command_db, "MAIL FROM");
                    } else if (strncasecmp(token, "RCPT TO", 7) == 0) {
                        strcpy(command_db, "RCPT TO");
                    } else {
                        sscanf(token, "%31s", command_db);
                    }
                    char* params = token + strlen(command_db);
                    while(*params == ' ' || *params == ':') params++; 
                    char param_json[512];
                    snprintf(param_json, sizeof(param_json), "\"%s\"", params);
                    char suite_id_str[16];
                    snprintf(suite_id_str, sizeof(suite_id_str), "%d", c->suite_id);
                    const char* pTest[3] = { suite_id_str, command_db, param_json };
                    PGresult* resTest = PQexecParams(conn,
                        "INSERT INTO teste (suite_id, tip, parametri) VALUES ($1::int, $2, $3::jsonb) RETURNING id;",
                        3, NULL, pTest, NULL, NULL, 0
                    );
                    if (PQresultStatus(resTest) == PGRES_TUPLES_OK) {
                        c->test_ids[c->test_count++] = atoi(PQgetvalue(resTest, 0, 0));
                    } else {
                        fprintf(stderr, "DB Error (%s): %s\n", command_db, PQerrorMessage(conn));
                    }
                    PQclear(resTest);
                    token = strtok_r(NULL, ",", &saveptr);
                }
                release_conn(conn);
            }
            c->stage = 6;
        } else {
            scriere(fd, "OK\n");
            c->stage = 6;
        }
        return 1;
    }}
    if(c->stage == 6) {
        if(c->commands[0] == '\0') {
            scriere(fd, "CONFIG_INVALID\n");
            c->stage = 0; 
            return 1;
        }
        if (strcmp(msg, "DA") == 0) {
            c->stage = 7;
        } 
        else 
        scriere(fd, "TEST_NOT_RUN\n");
    }
if(c->stage == 7) {
    printf("[server] Client %d ruleaza testele: %s\n", fd, c->commands);
    fflush(stdout);
    if(c->results) {
        free(c->results);
        c->results = NULL;
    }
    c->results_size = 0;
    pthread_t tid;
    if (pthread_create(&tid, NULL, run_tests, c) != 0) {
        scriere(fd, "EROARE_SISTEM\n");
        return 1;
    }
    pthread_detach(tid);
    c->stage = 8;
    scriere(fd, "OK_TESTE\n"); 
    return 1;
}
    if(c->stage == 8) {
        if (!c->ready_to_send) {
            scriere(fd, "WAIT\n");
            return 1;
        }
        scriere(fd, "TESTE_FINALIZATE\n");
        char rasp[10];
    memset(rasp, 0, sizeof(rasp)); 
    int n = read(fd, rasp, sizeof(rasp) - 1);
    if(n <= 0) return 0;
    rasp[n] = '\0';
    if (strstr(rasp, "CHECK") != NULL) {
        memset(rasp, 0, sizeof(rasp));
        n = read(fd, rasp, sizeof(rasp) - 1);
        if(n <= 0) return 0;
        rasp[n] = '\0';
    }
    printf("[DEBUG] Serverul a primit: '%s' (lungime: %ld)\n", rasp, strlen(rasp));
    for(int i = 0; i < n; i++) {
        if(rasp[i] == '\n' || rasp[i] == '\r' || rasp[i] == ' ') 
            rasp[i] = '\0';
    }
        if(strncmp(rasp, "DA",2) == 0){
            if (!c->results) {
                c->results_size = 8192;
                c->results = malloc(c->results_size);
                if(!c->results) return 0;
                c->results[0] = '\0';
            }
            PGconn* conn = get_free_conn();
            if(conn){
                char rulare_id_str[16];
                snprintf(rulare_id_str, sizeof(rulare_id_str), "%d", c->rulare_id);
                char query[256];
                snprintf(query, sizeof(query),
                "SELECT t.tip, r.succes, r.mesaj, r.latenta_ms "
                "FROM rezultate r "
                "JOIN teste t ON r.test_id = t.id "
                "WHERE r.rulare_id=%s;",
                rulare_id_str);
                PGresult* res = PQexec(conn, query);
                if(PQresultStatus(res) == PGRES_TUPLES_OK){
                    for(int i=0; i<PQntuples(res); i++){
                        char buffer[1024];
                        snprintf(buffer, sizeof(buffer), "Comanda: %s | Succes: %s | Latenta: %s ms\n",
                        PQgetvalue(res, i, 0),
                        (strcmp(PQgetvalue(res, i, 1), "t") == 0) ? "DA" : "NU",
                        PQgetvalue(res, i, 3));
                        size_t need = strlen(c->results) + strlen(buffer) + 1;
                        if (need >= c->results_size) {
                            c->results_size *= 2;
                            char* tmp = realloc(c->results, c->results_size);
                            if (!tmp) { free(c->results); release_conn(conn); return 0; }
                            c->results = tmp;
                        }
                        strcat(c->results, buffer);
                    }
                }
                PQclear(res);
                snprintf(query, sizeof(query),
                         "SELECT timestamp, nivel, mesaj FROM loguri WHERE rulare_id=%s ORDER BY timestamp;",
                         rulare_id_str);
                res = PQexec(conn, query);
                if(PQresultStatus(res) == PGRES_TUPLES_OK){
                    strcat(c->results, "\nLOGS:\n");
                    for(int i=0; i<PQntuples(res); i++){
                        char buffer[1024];
                        snprintf(buffer, sizeof(buffer), "[%s] %s: %s\n",
                                 PQgetvalue(res,i,0),
                                 PQgetvalue(res,i,1),
                                 PQgetvalue(res,i,2));
                        size_t need = strlen(c->results) + strlen(buffer) + 1;
                        if (need >= c->results_size) {
                            c->results_size *= 2;
                            char* tmp = realloc(c->results, c->results_size);
                            if (!tmp) { free(c->results); release_conn(conn); return 0; }
                            c->results = tmp;
                        }
                        strcat(c->results, buffer);
                    }
                }
                PQclear(res);
                release_conn(conn);
                scriere(fd, c->results);
                free(c->results);
c->results = NULL;
c->results_size = 0;
            }
        } else {
            scriere(fd, "Rezultatele nu vor fi afisate.\n");
        }

c->ready_to_send = 0;
c->stage = 0;
        return 1;
    }
    if (c->stage == 10) {
        if(c->results) {
            free(c->results);
            c->results = NULL;
        }
        c->results_size = 0;
        int id_ales = atoi(msg);
        if (id_ales <= 0) {
            scriere(fd, "INVALID_ID\n");
            c->stage = 0; 
            return 1;
        }
        PGconn* conn = get_free_conn();
        char query[512];
        snprintf(query, sizeof(query), 
        "SELECT s.host, s.port, s.tip, t.tip, t.id, st.id " 
        "FROM teste t "
        "JOIN suite_teste st ON t.suite_id = st.id "
        "JOIN servere s ON st.server_id = s.id "
        "WHERE t.id = %d;", id_ales);
        PGresult* res = PQexec(conn, query);
        if (PQntuples(res) > 0) {
            strcpy(c->host, PQgetvalue(res, 0, 0));
            c->port = atoi(PQgetvalue(res, 0, 1));
            strcpy(c->server_type, PQgetvalue(res, 0, 2));
            strcpy(c->commands, PQgetvalue(res, 0, 3));
            c->test_ids[0] = atoi(PQgetvalue(res, 0, 4));
            c->suite_id = atoi(PQgetvalue(res, 0, 5)); 
            c->test_count = 1;
            c->ready_to_send = 0;
            pthread_t tid;
            pthread_create(&tid, NULL, run_tests, c);
            pthread_detach(tid);
            c->stage = 8; 
            scriere(fd, "OK_TESTE\n");
        } else {
            scriere(fd, "ID_NEGASIT\n");
        }
        PQclear(res);
        release_conn(conn);
        return 1;
    }
    if(c->stage == 20) {
        int rulare_id_ales = atoi(msg);
        PGconn* conn = get_free_conn();
        char* detalii = malloc(8192); 
        detalii[0] = '\0';
        char query[512];
        snprintf(query, sizeof(query),
                 "SELECT t.tip, r.succes, r.latenta_ms FROM rezultate r "
                 "JOIN teste t ON r.test_id = t.id WHERE r.rulare_id = %d;", rulare_id_ales);
        PGresult* res = PQexec(conn, query);
        strcat(detalii, "REZULTATE COMENZI\n");
        for(int i = 0; i < PQntuples(res); i++) {
            char r[256];
            snprintf(r, sizeof(r), "CMD: %s | %s | %s ms\n", 
                     PQgetvalue(res, i, 0), 
                     (strcmp(PQgetvalue(res, i, 1), "t") == 0 ? "SUCCESS" : "FAIL"),
                     PQgetvalue(res, i, 2));
            strcat(detalii, r);
        }
        PQclear(res);
        snprintf(query, sizeof(query), "SELECT nivel, mesaj FROM loguri WHERE rulare_id = %d;", rulare_id_ales);
        res = PQexec(conn, query);
        strcat(detalii, "\nLOGURI SISTEM\n");
        for(int i = 0; i < PQntuples(res); i++) {
            char l[512];
            snprintf(l, sizeof(l), "[%s] %s\n", PQgetvalue(res, i, 0), PQgetvalue(res, i, 1));
            strcat(detalii, l);
        }
        PQclear(res);
        release_conn(conn);
        scriere(fd, detalii);
        free(detalii);
        c->stage = 0; 
        return 1;
    }
}    
void remove_client(int fd) {
    int i, j;
    for(i = 0; i < client_count; i++) {
        if(clients[i].fd == fd) {
            for(j = i; j < client_count - 1; j++) {
                clients[j] = clients[j+1];
            }
            client_count--;
            printf("[server] Client %d eliminat din structura de date. Clienti ramasi: %d\n", fd, client_count);
            return;
        }
    }
}
int main() {
    init_db_pool();
    struct sockaddr_in server_addr, client_addr;
    fd_set readfds, actfds;
    struct timeval tv;
    int sd, client, fd, nfds;
    socklen_t len;
    int optval=1;

    if((sd=socket(AF_INET,SOCK_STREAM,0))==-1) {
         perror("socket"); 
         return errno; 
    }

    setsockopt(sd,SOL_SOCKET,SO_REUSEADDR,&optval,sizeof(optval));
    bzero(&server_addr,sizeof(server_addr));
    server_addr.sin_family=AF_INET;
    server_addr.sin_addr.s_addr=htonl(INADDR_ANY);
    server_addr.sin_port=htons(PORT);

    if(bind(sd,(struct sockaddr*)&server_addr,sizeof(server_addr))==-1){ 
        perror("bind"); 
        return errno; 
    }

    if(listen(sd,5)==-1){ 
        perror("listen"); 
        return errno; 
    }

    FD_ZERO(&actfds);
    FD_SET(sd,&actfds);
    nfds=sd;
    tv.tv_sec=1; tv.tv_usec=0;

    printf("[server] Asteptam la portul %d...\n",PORT);

    while(1){
        memcpy(&readfds,&actfds,sizeof(readfds));
        if(select(nfds+1,&readfds,NULL,NULL,&tv)<0){ 
            perror("select"); 
            return errno;
        }

        if(FD_ISSET(sd,&readfds)){
            len=sizeof(client_addr);
            client=accept(sd,(struct sockaddr*)&client_addr,&len);
            if(client<0){ 
                perror("accept"); 
                continue;
            }
            FD_SET(client,&actfds);
            if(nfds<client) nfds=client;
            printf("[server] S-a conectat clientul %d de la %s\n", client, conv_addr(client_addr));
            fflush(stdout);
        }

        for(fd=0; fd<=nfds; fd++){
            if(fd!=sd && FD_ISSET(fd,&readfds)){
             if(!sayHello(fd)){
                        printf("[server] Client %d s-a deconectat.\n",fd);
                        close(fd);
                        FD_CLR(fd,&actfds);
                        remove_client(fd);
            }
        }
    }
}
}