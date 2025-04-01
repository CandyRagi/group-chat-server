#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#define PRINT                                                                  \
  true // for printing debuged code (change it false for final submission)
#define CLIENT_CAP 100
#define BUFFER 1024

// structs
typedef struct {
  int socket;
  struct sockaddr_in address;
  bool active;
  bool sent_type1;
} client_t;

typedef struct {
  client_t *clients;
  int max_clients;
  int connected_clients;
  int read_clients;
  pthread_mutex_t clients_mutex;
} server_t;

server_t server; // initalizing server

// server funcs
void *handle_client(void *arg);
void brodcast(uint8_t *message, int message_len);
void clean_and_exit(int exit_code);

// main func
int main(int argc, char *argv[]) {
  if (argc != 3) {
    printf("Usage: %s <port> <# of clients>\n", argv[0]);
    return EXIT_FAILURE;
  }

  int port = atoi(argv[1]);
  server.max_clients = atoi(argv[2]);

  if (server.max_clients > CLIENTS_CAP) {
    printf("Clients OverCap %d \n", CLIENT_CAP);
    return EXIT_FAILURE;
  }

  server.clients = calloc(server.max_clients, sizeof(client_t));
  server.connected_clients = 0;
  server.ready_clients = 0;

  if (pthread_mutex_init(&server.clients_mutex, NULL) != 0) {
    printf("Mutex intitalization Failed\n");
    free(server.clients);
    return EXIT_FAILURE;
  }
}

// Signal Handler
signal(SIGINT, cleanup_and_exit);

// Create socket
int socket = socket(AF_INET, SOCK_STREAM, 0);
if (socket == -1) {
  perror("Socket creation failed");
  cleanup_and_exit(EXIT_FAILURE);
}

// Set socket options
int opt = 1;
if (setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
  perror("Socket options intialization failed");
  close(socket);
  cleanup_and_exit(EXIT_FAILURE);
}

// Server Address
struct sockaddr_in address;
memset(&address, 0, sizeof(address));
address.sin_family = AF_INET;
address.sin_addr.s_addr = INADDR_ANY;
address.sin_port = htons(port);

// Bind socket
if (bind(socket, (struct sockaddr *)&address, sizeof(address)) == -1) {
  perror("Failed to Bind Socket");
  close(socket);
  cleanup_and_exit(EXIT_FAILURE);
}

// Listen for connections
if (listen(socket, server.max_clients) == -1) {
  perror("failed to listen");
  close(socket);
  cleanup_and_exit(EXIT_FAILURE);
}
