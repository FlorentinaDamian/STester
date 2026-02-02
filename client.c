#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <errno.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <arpa/inet.h>
#include <string.h>
extern int errno;
int port;
void citire(int sd, char raspuns[],int dim) {
    int n;
    if ((n=read(sd, raspuns, dim-1))<0) 
    {perror("[client] Eroare la read()");return;}
    raspuns[n]='\0';
    if(n > 0 && raspuns[n-1]=='\n')
    raspuns[n-1]='\0';
}
void scriere(int sd, char msg[]) {
    int n = write(sd, msg, strlen(msg));
    if (n < 0) {
        perror("[client] Eroare la write()");
        return;
    }
}
void alege_server(int sd){
    char buffer[100],user[10];
    int valid = 0;
    while (!valid) {
        printf("Alege tipul serverului (FTP, HTTP, SMTP): ");
        fgets(user, 10, stdin);
        if (user[strlen(user)-1] == '\n') 
        user[strlen(user)-1] = '\0';
        scriere(sd, user);
        citire(sd,buffer,sizeof(buffer));
        printf("[SERVER] %s\n", buffer);
        if (strcmp(buffer, "VALID") == 0) 
        valid = 1;
        else 
        printf("[CLIENT] Trebuie sa introduci un server din lista.\n");
    }
}
void alege_ip(int sd) {
    char buffer[512],ip[20];
    int valid = 0;
    while (!valid) {
        printf("[CLIENT] Introdu adresa IP a serverului de test: ");
        fgets(ip, 20, stdin);
        if (ip[strlen(ip)-1] == '\n') 
        ip[strlen(ip)-1] = '\0';
        scriere(sd,ip);
        citire(sd,buffer,sizeof(buffer));
        printf("[SERVER] %s\n", buffer);
        if (strcmp(buffer, "VALID") == 0)
         valid = 1;
        else
         printf("[CLIENT] Adresa IP invalida. Reincercati.\n");
    }
}
void alege_port(int sd) {
    char buffer[512], port[10], rasp[10];
    int valid = 0;
    while (!valid) {
        printf("[CLIENT] Introdu portul serverului de test: ");
        fgets(port, 10, stdin);
        if (port[strlen(port)-1] == '\n') 
            port[strlen(port)-1] = '\0';
        scriere(sd, port);
        citire(sd, rasp, sizeof(rasp));
        printf("[SERVER] %s\n", rasp);
        if (strcmp(rasp, "VALID") == 0) {
            valid = 1;
            scriere(sd, "OK\n");                
            citire(sd, buffer, sizeof(buffer)); 
            printf("[SERVER] Lista de comenzi disponibile:\n%s\n", buffer);
        } else {
            printf("[CLIENT] Port invalid. Reincercati.\n");
        }
    }
}

void trimite_com(int sd) {
    char msg[512], buffer[512];
    printf("[CLIENT] Introdu comenzi: ");
    fgets(msg, sizeof(msg), stdin);
    if (msg[strlen(msg)-1] == '\n') 
    msg[strlen(msg)-1] = '\0';
    scriere(sd, msg);
    citire(sd,buffer,sizeof(buffer));
    printf("[SERVER] %s\n", buffer);
    }

void salveaza(int sd) {
    char msg[10], buffer[512];
    printf("[CLIENT] Doriti sa salvati configuratia?(DA/NU): ");
    fgets(msg, sizeof(msg), stdin);
    if (msg[strlen(msg)-1] == '\n') 
    msg[strlen(msg)-1] = '\0';
    scriere(sd, msg);
    citire(sd,buffer,sizeof(buffer));
    printf("[SERVER] %s\n", buffer);
}
void primeste_rezultate(int sd) {
    char buffer[4096];
    printf("[CLIENT] Se asteapta rezultatele...\n");
    while(1) {
        scriere(sd, "CHECK\n"); 
        citire(sd, buffer, sizeof(buffer));
        if(strcmp(buffer, "TESTE_FINALIZATE") == 0) {
            char rasp[10];
            printf("\n[CLIENT] GATA! Doriti sa vedeti rezultatele? (DA/NU): ");
            fgets(rasp, sizeof(rasp), stdin);
            if(rasp[strlen(rasp)-1]=='\n') rasp[strlen(rasp)-1]='\0';
            
            scriere(sd, rasp);  
            
            if(strcmp(rasp, "DA") == 0) {
                memset(buffer, 0, sizeof(buffer));
                citire(sd, buffer, sizeof(buffer));
                printf("\n=== REZULTATE ===\n%s\n", buffer);
            }
            break; 
        } 
        else {
            printf("."); 
            fflush(stdout);
            sleep(2); 
        }
    }
}
void ruleaza(int sd) { 
    char msg[10], buffer[512];
    printf("[CLIENT] Doriti sa rulati testele?(DA/NU): "); 
    fgets(msg, sizeof(msg), stdin); 
    if (msg[strlen(msg)-1] == '\n') msg[strlen(msg)-1] = '\0'; 
    scriere(sd, msg); 
    citire(sd, buffer, sizeof(buffer)); 
    if(strcmp(buffer, "OK_TESTE") == 0) {
        printf("[SERVER] Testele au fost lansate cu succes.\n");
    } else {
        printf("[SERVER] Testele nu au fost rulate.\n");
    }
}
void alege_si_ruleaza(int sd) {
    char buffer[4096]; 
    memset(buffer, 0, sizeof(buffer));

    scriere(sd, "LISTEAZA_TESTE_DISPONIBILE\n");
    citire(sd, buffer, sizeof(buffer));
    
    if (strlen(buffer) == 0 || strstr(buffer, "Niciun test")) {
        printf("\n[CLIENT] Nu exista teste salvate in baza de date.\n");
        return;
    }

    printf("\nTOATE TESTELE DIN BAZA DE DATE\n");
    printf("%s", buffer);
    
    printf("Introduceti ID-ul testului de executat: ");
    char id_test[10];
    fgets(id_test, sizeof(id_test), stdin);
    id_test[strcspn(id_test, "\n")] = 0;

    scriere(sd, id_test); 
    memset(buffer, 0, sizeof(buffer));
    citire(sd, buffer, sizeof(buffer)); 
    if(strcmp(buffer, "OK_TESTE") == 0) {
        printf("[CLIENT] Testul a pornit. Asteptam rezultate...\n");
        primeste_rezultate(sd);
    } else {
        printf("[SERVER] Eroare: %s\n", buffer);
    }
}
int main(int argc, char* argv[]) {
    int sd, bytes;
    struct sockaddr_in server;
    char msg[100], buffer[512];
    if (argc != 3) 
    { 
        printf("Sintaxa: %s <adresa_server> <port>\n", argv[0]); 
        return -1;
    }
    port = atoi (argv[2]);
  if ((sd = socket (AF_INET, SOCK_STREAM, 0)) == -1)
    {
      perror ("[client] Eroare la socket().\n");
      return errno;
    }
    server.sin_family = AF_INET;
    server.sin_addr.s_addr = inet_addr(argv[1]);
    server.sin_port = htons(atoi(argv[2]));
    if (connect(sd, (struct sockaddr*)&server, sizeof(server)) == -1)
     { 
        perror("connect"); 
        return errno;
     }
    char choice[50];
    while(1){
        printf("[CLIENT]Alegeti o comanda: RUN_TEST CREEAZA_CONFIGURATIE VEZI_REZULTATE QUIT\n");
        fgets(choice, sizeof(choice), stdin);
        if (choice[strlen(choice)-1] == '\n') 
           choice[strlen(choice)-1] = '\0';
        if(strcmp(choice,"QUIT")==0){
            printf("Conexiune incheiata...\n");
            close(sd);
            break;
        }
        else if(strcmp(choice,"RUN_TEST")==0){
            alege_si_ruleaza( sd);
        }
        else if(strcmp(choice,"CREEAZA_CONFIGURATIE")==0){
            scriere(sd, "NEW_CONFIG\n");
            citire(sd, buffer, sizeof(buffer));
            alege_server(sd);
            alege_ip(sd);
            alege_port(sd);
            trimite_com(sd);
            salveaza(sd);
            ruleaza(sd);         
            primeste_rezultate(sd);  
        }
        else if(strcmp(choice, "VEZI_REZULTATE") == 0) {
            scriere(sd, "LISTA_RULARI\n");
            char buffer[4096];
            citire(sd, buffer, sizeof(buffer));
            printf("\nISTORIC RULARI\n%s\n", buffer);
        
            printf("Introduceti ID-ul rularii pentru detalii: ");
            char id_ales[10];
            fgets(id_ales, sizeof(id_ales), stdin);
            id_ales[strcspn(id_ales, "\n")] = 0;
        
            scriere(sd, id_ales); 
            
            memset(buffer, 0, sizeof(buffer));
            citire(sd, buffer, sizeof(buffer));
            printf("\nDETALII RULARE [%s]\n%s\n", id_ales, buffer);
        }
    }
    close(sd);
    return 0;
}
