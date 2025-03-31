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
