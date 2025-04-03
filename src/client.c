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
    sprintf(str + i * 2, "%02X", buf[i]);
  }
  str[buf_size * 2] = '\0';
  return 0;
}

typedef struct {
  int socket;
  char *server_ip;
  int server_port;
  int num_messages;
  char *log_file_path;
  FILE *log_file;
  bool running;
  pthread_mutex_t running_mutex;

} client_t;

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

  client.socket = socket(AF_INET, SOCK_STREAM, 0);
  if (client.socket == -1) {
    perror("Failed to create Socket");
    fclose(client.log_file);
    pthread_mutex_destroy(&client.running_mutex);
    return EXIT_FAILURE;
  }

  // Create Socket
  struct sockaddr_in server_address;
  memset(&server_address, 0, sizeof(server_address));
  server_address.sin_family = AF_INET;
  server_address.sin_port = htons(client.server_port);

  if (inet_pton(AF_INET, client.server_ip, &server_address.sin_addr) <= 0) {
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

  if (pthread_create(&receiver, NULL, reciver_thread, NULL) != 0) {
    perror("Failed to create threads");
    close(client.socket);
    fclose(client.log_file);
    pthread_mutex_destroy(&client.running_mutex);
    return EXIT_FAILURE;
  }

  if (pthread_create(&sender, NULL, sender_thread, NULL) != 0) {
    perror("Failed to create threads");
    close(client.socket);
    fclose(client.log_file);
    pthread_mutex_destroy(&client.running_mutex);
    return EXIT_FAILURE;
  }

  // Wait for threads to finish
  pthread_join(sender, NULL);
  pthread_join(receiver, NULL);

  // cleanup
  cleanup_and_exit(EXIT_SUCCESS);
  return EXIT_SUCCESS;
}

void *sender_thread(void *arg) {
  (void)arg;

  // send random messages
  for (int i = 0; i < client.num_messages; i++) {
    // Genrate random byte
    uint8_t random_bytes[RANDOM_BYTES_SIZE];
    if (getentropy(random_bytes, RANDOM_BYTES_SIZE) != 0) {
      perror("Failed to genrate random bytes");
      continue;
    }

    // Convert to hex string
    char hex_string[RANDOM_BYTES_SIZE * 2 + 1];
    if (convert(random_bytes, RANDOM_BYTES_SIZE, hex_string,
                sizeof(hex_string)) != 0) {
      perror("Failed to genrate hex string from random bytes");
      continue;
    }

    // Create message
    uint8_t message[BUFFER_SIZE];
    message[0] = 0;
    strcpy((char *)(message + 1), hex_string);
    int message_len = 1 + strlen(hex_string);
    message[message_len++] = '\n'; // Add new line

    // Send Message
    if (send(client.socket, message, message_len, 0) == -1) {
      perror("Failed to send message");
      break;
    }

    // sleep to prevent flooding
    usleep(10000);
  }

  // Sent type 1 Message
  uint8_t type1_message[2] = {1, '\n'};
  if (send(client.socket, type1_message, 2, 0) == -1) {
    perror("Failed to send type1 message");
  }

  return NULL;
}

void *reciver_thread(void *arg) {
  (void)arg;
  uint8_t buffer[BUFFER_SIZE];

  while (1) {
    pthread_mutex_lock(&client.running_mutex);
    bool is_running = client.running;
    pthread_mutex_unlock(&client.running_mutex);

    if (!is_running) {
      break;
    }

    memset(buffer, 0, BUFFER_SIZE);
    int message_len = 0;
    int newline_found = 0;

    // Read until newline or buffer full
    while (!newline_found && message_len < BUFFER_SIZE - 1) {
      int bytes_read = recv(client.socket, buffer + message_len, 1, 0);
      if (bytes_read <= 0) {
        if (bytes_read == 0) {
          printf("Server Disconnected\n");
        } else {
          perror("recv failed");
        }

        pthread_mutex_lock(&client.running_mutex);
        client.running = false;
        pthread_mutex_unlock(&client.running_mutex);
        return NULL;
      }

      message_len++;

      if (buffer[message_len - 1] == '\n') {
        newline_found = 1;
      }
    }

    // Process based on type
    uint8_t message_type = buffer[0];

    if (message_type == 0) // Regular message
    {
      // Extract info
      uint32_t ip;
      uint16_t port;

      memcpy(&ip, &buffer[1], sizeof(ip));
      memcpy(&port, &buffer[1 + sizeof(ip)], sizeof(port));

      // Convert IP to string
      char ip_str[INET_ADDRSTRLEN];
      struct in_addr ip_addr;
      ip_addr.s_addr = ip;
      inet_ntop(AF_INET, &ip_addr, ip_str, INET_ADDRSTRLEN);

      // Extract message content
      int header_size = 1 + sizeof(ip) + sizeof(port);
      buffer[message_len - 1] = '\0';

      // Print to console
      printf("%-15s%-10u%s\n", ip_str, ntohs(port), buffer + header_size);

      // Write to log File
      fprintf(client.log_file, "%-15s%-10u%s\n", ip_str, ntohs(port),
              buffer + header_size);
      fflush(client.log_file);
    } else if (message_type == 1) {
      printf("Recived termination message.Exiting...\n");

      pthread_mutex_lock(&client.running_mutex);
      client.running = false;
      pthread_mutex_unlock(&client.running_mutex);

      break;
    }
  }
  return NULL;
}

void cleanup_and_exit(int exit_code) {
  printf("Cleaning up and Exiting....\n");

  pthread_mutex_lock(&client.running_mutex);
  client.running = false;
  pthread_mutex_unlock(&client.running_mutex);

  close(client.socket);
  fclose(client.log_file);
  pthread_mutex_destroy(&client.running_mutex);

  exit(exit_code);
}
