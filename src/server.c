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
  int ready_clients;
  pthread_mutex_t clients_mutex;
  int server_socket;
} server_t;

server_t server; // initalizing server

// server funcs
void *handle_client(void *arg);
void broadcast_message(uint8_t *message, int message_len);
void cleanup_and_exit(int exit_code);

// main func
int main(int argc, char *argv[]) {
  if (argc != 3) {
    printf("Usage: %s <port> <# of clients>\n", argv[0]);
    return EXIT_FAILURE;
  }

  int port = atoi(argv[1]);
  server.max_clients = atoi(argv[2]);

  if (server.max_clients > CLIENT_CAP) {
    printf("Clients OverCap %d \n", CLIENT_CAP);
    return EXIT_FAILURE;
  }

  server.clients = calloc(server.max_clients, sizeof(client_t));
  if (server.clients == NULL) {
    perror("Failed to allocate memory");
    return EXIT_FAILURE;
  }
  server.connected_clients = 0;
  server.ready_clients = 0;

  if (pthread_mutex_init(&server.clients_mutex, NULL) != 0) {
    printf("Mutex intitalization Failed\n");
    free(server.clients);
    return EXIT_FAILURE;
  }

  // Signal Handler
  signal(SIGINT, cleanup_and_exit);

  // Create socket
  server.server_socket = socket(AF_INET, SOCK_STREAM, 0);
  if (server.server_socket == -1) {
    perror("Socket creation failed");
    cleanup_and_exit(EXIT_FAILURE);
  }

  // Set socket options
  int opt = 1;
  if (setsockopt(server.server_socket, SOL_SOCKET, SO_REUSEADDR, &opt,
                 sizeof(opt)) == -1) {
    perror("Socket options intialization failed");
    close(server.server_socket);
    cleanup_and_exit(EXIT_FAILURE);
  }

  // Server Address
  struct sockaddr_in address;
  memset(&address, 0, sizeof(address));
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = INADDR_ANY;
  address.sin_port = htons(port);

  // Bind socket
  if (bind(server.server_socket, (struct sockaddr *)&address,
           sizeof(address)) == -1) {
    perror("Failed to Bind Socket");
    close(server.server_socket);
    cleanup_and_exit(EXIT_FAILURE);
  }

  // Listen for connections
  if (listen(server.server_socket, server.max_clients) == -1) {
    perror("failed to listen");
    close(server.server_socket);
    cleanup_and_exit(EXIT_FAILURE);
  }

  printf("Server started on Port: %d, waiting for %d clients", port,
         server.max_clients);

  // Accept clients and create threads
  while (1) {
    client_t new_client;
    socklen_t client_addr_len = sizeof(new_client.address);

    int client_socket =
        accept(server.server_socket, (struct sockaddr *)&new_client.address,
               &client_addr_len);
    if (client_socket == -1) {
      perror("Connection Failed");
      continue;
    }

    pthread_mutex_lock(&server.clients_mutex);

    int i;
    for (i = 0; i < server.max_clients; i++) {
      if (!server.clients[i].active) {
        server.clients[i].socket = client_socket;
        server.clients[i].address = new_client.address;
        server.clients[i].active = true;
        server.clients[i].sent_type1 = false;
        server.connected_clients++;
        break;
      }
    }

    pthread_mutex_unlock(&server.clients_mutex);

    if (i == server.max_clients) {
      printf("Too many clients\n");
      close(client_socket);
      continue;
    }

    pthread_t thread;
    int *client_id = malloc(sizeof(int));
    if (client_id == NULL) {
      perror("Failed to allocate memeory for client_id");
      close(client_socket);

      pthread_mutex_lock(&server.clients_mutex);
      server.clients[i].active = false;
      server.connected_clients--;
      pthread_mutex_unlock(&server.clients_mutex);
      continue;
    }

    *client_id = i;

    if (pthread_create(&thread, NULL, handle_client, client_id) != 0) {
      perror("Failed to create thread");
      close(client_socket);
      free(client_id);

      pthread_mutex_lock(&server.clients_mutex);
      server.clients[i].active = false;
      server.connected_clients--;
      pthread_mutex_unlock(&server.clients_mutex);

      continue;
    }
    pthread_detach(thread);
  }
  cleanup_and_exit(EXIT_SUCCESS);
  return EXIT_SUCCESS;
}
void *handle_client(void *arg) {
  int client_id = *((int *)arg);
  free(arg);

  client_t *client = &server.clients[client_id];
  uint8_t buffer[BUFFER];

  // Client handling loop
  while (1) {
    memset(buffer, 0, BUFFER);
    int message_len = 0;
    int newline_found = false;

    // Read until newline or buffer is full
    while (!newline_found && message_len < BUFFER - 1) {
      int bytes_read = recv(client->socket, buffer + message_len, 1, 0);

      if (bytes_read <= 0) {
        if (bytes_read == 0) {
          printf("Client disconnected\n");

        } else {
          perror("recv failed");
        }

        pthread_mutex_lock(&server.clients_mutex);
        client->active = false;
        server.connected_clients--;
        close(client->socket);
        pthread_mutex_unlock(&server.clients_mutex);

        return NULL;
      }

      message_len++;

      if (buffer[message_len - 1] == '\n') {
        newline_found = 1;
      }
    }

    // process messages based on types
    uint8_t message_type = buffer[0];

    if (message_type == 0) // regular message
    {                      // modify message with senders address
      uint8_t modified_message[BUFFER];
      modified_message[0] = 0;

      // Add senders IP
      uint32_t ip = client->address.sin_addr.s_addr;
      memcpy(&modified_message[1], &ip, sizeof(ip));

      // Add senders port (2 bytes)
      uint16_t port = client->address.sin_port;
      memcpy(&modified_message[5], &port, sizeof(port));

      // Add original message content
      int header_size = 7;
      memcpy(&modified_message[header_size], &buffer[1], message_len - 1);

      // Broadcast Modified Message
      broadcast_message(modified_message, 7 + message_len - 1);

    } else if (message_type == 1) // Termination message
    {
      pthread_mutex_lock(&server.clients_mutex);
      client->sent_type1 = true;
      server.ready_clients++;

      // verify all clients termination message sent
      if (server.ready_clients == server.connected_clients) {
        uint8_t type1_message[2] = {1, '\n'};
        pthread_mutex_unlock(&server.clients_mutex);

        broadcast_message(type1_message, 2);
        printf("Sent type 1 message to all clients. Shutting down....\n");

        // Wait
        sleep(1);
        cleanup_and_exit(EXIT_SUCCESS);
      } else {

        pthread_mutex_unlock(&server.clients_mutex);
      }
    }
  }

  return NULL;
}

void broadcast_message(uint8_t *message, int message_len) {
  pthread_mutex_lock(&server.clients_mutex);

  for (int i = 0; i < server.max_clients; i++) {
    if (server.clients[i].active) {
      ssize_t bytes_sent =
          send(server.clients[i].socket, message, message_len, 0);
      if (bytes_sent == -1) {
        perror("Failed to send a message");
        server.clients[i].active = false;
        server.connected_clients--;
        close(server.clients[i].socket);
      }
    }
  }
  pthread_mutex_unlock(&server.clients_mutex);
}

void cleanup_and_exit(int exit_code) {
  printf("Cleaning up and exit....\n");
  close(server.server_socket);
  pthread_mutex_destroy(&server.clients_mutex);

  free(server.clients);
  exit(exit_code);
}
