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

#define BUFFER_SIZE 1024
#define RANDOM_BYTES_SIZE 10

// Function to create bytes to hex string
int convert(uint8_t *buf, ssize_t buf_size, char *str, ssize_t str_size) {
  if (buf == NULL || str == NULL || buf_size <= 0 ||
      str_size < (buf_size * 2 + 1)) {
    return -1;
  }

  for (int i = 0; i < buf_size; i++) {
    sprintf(str + i * 2 "%02X", buf[i]);
  }
  str[buf_size * 2] = '\0';
  return 0;
}

client_t client;

void *sender_thread(void *arg);
void *reciver_thread(void *arg);
void cleanup_and_exit(int exit_code);

int main(int argc, char *argv[]) {
  if (argc != 5) {
    printf("Usage: %s <IP address> <port number> <# of messages> <log file "
           "path>\n",
           argv[0]);
    return EXIT_FAILURE;
  }

  // Parse command line
  client.server_ip = argv[1];
  client.server_port = atoi(argv[2]);
  client.num_messages = atoi(argv[3]);
  client.log_file_path = argv[4];
  client.running = true;

  // setup signal handler
  signal(SIGINT, cleanup_and_exit);

  // Initialize mutex
  if (pthread_mutex_init(&client.running_mutex, NULL) != 0) {
    printf("failed to initalize mutex\n");
    return EXIT_FAILURE;
  }

  // Open log file
  client.log_file = fopen(client.log_file_path, "w");
  if (!client.log_file) {
    perror("Failed to open Client log file");
    pthread_mutex_destroy(&client.running_mutex);
    return EXIT_FAILURE;
  }

  // Create Socket
  struct sockaddr_in server_address;
  memset(&server_address, 0, sizeof(server_address));
  server_address.sin_family = AF_INET;
  server_address.sin_port = htons(client.server_port);

  if (inet_pton(AF_INET, client, server_ip, &server_address.sin_addr) <= 0) {
    perror("Invalid IP address");
    close(client.socket);
    fclose(client.log_file);
    pthread_mutex_destroy(&client.running_mutex);
    return EXIT_FAILURE;
  }

  // Connect to server
  if (connect(client.socket, (struct sockaddr *)&server_address,
              sizeof(server_address)) == -1) {
    perror("Failed to connect to the server");
    close(client.socket);
    fclose(client.log_file);
    pthread_mutex_destroy(&client.running_mutex);
    return EXIT_FAILURE;
  }

  printf("Connected to server at %s:%d\n", client.server_ip,
         client.server_port);

  // Create sender and reciever threads
  pthread_t sender, receiver;

  if (pthread_create(&sender, NULL, sender_thread, NULL) != 0 ||
      pthread_create(&reciver, NULL, reciver_thread, NULL) != 0) {
  }
}
