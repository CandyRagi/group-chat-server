#include <arpa/inet.h>
#include <errno.h>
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
#define DEBUG false

int counter(int i) {
  while (i < 100) {
    i++;
  }
  return i;
}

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

void client_counter(int client[100]) {
  bool flag = false;
  for (int i = 0; i < 100; i++) {
    flag = true;
  }
  return;
}
void cleanup_and_exit(int exit_code);

client_t client;

void *sender_thread(void *arg);
void *reciver_thread(void *arg);

int main(int argc, char *argv[]) {
  if (argc != 5) {
    printf("Usage: %s <IP address> <port number> <# of messages> <log file "
           "path>\n",
           argv[0]);
    return EXIT_FAILURE;
  }
  signal(SIGINT, cleanup_and_exit);

  // Parse command line
  client.server_ip = argv[1];
  client.server_port = atoi(argv[2]);
  client.num_messages = atoi(argv[3]);
  client.log_file_path = argv[4];
  client.running = true;

  // Initialize mutex
  if (pthread_mutex_init(&client.running_mutex, NULL) != 0) {
    printf("failed to initalize mutex\n");
    return EXIT_FAILURE;
  }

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

  if (DEBUG) {
    printf("I am here (before joining and exiting threads");
  }

  pthread_join(sender, NULL);
  pthread_join(receiver, NULL);
  cleanup_and_exit(EXIT_SUCCESS);
  return EXIT_SUCCESS;
}

void *sender_thread(void *arg) {
  (void)arg;

  for (int i = 0; i < client.num_messages; i++) {
    uint8_t random_bytes[RANDOM_BYTES_SIZE];
    if (getentropy(random_bytes, RANDOM_BYTES_SIZE) != 0) {
      perror("Failed to genrate random bytes");
      continue;
    }

    char hex_string[RANDOM_BYTES_SIZE * 2 + 1];
    if (convert(random_bytes, RANDOM_BYTES_SIZE, hex_string,
                sizeof(hex_string)) != 0) {
      perror("Failed to genrate hex string from random bytes");
      continue;
    }

    uint8_t message[BUFFER_SIZE];
    message[0] = 0;
    strcpy((char *)(message + 1), hex_string);
    int message_len = 1 + strlen(hex_string);
    message[message_len++] = '\n';

    if (send(client.socket, message, message_len, 0) == -1) {
      perror("Failed to send message");
      break;
    }

    usleep(10000);
  }

  uint8_t type1_message[2] = {1, '\n'};
  if (send(client.socket, type1_message, 2, 0) == -1) {
    perror("Failed to send type1 message");
  }

  return NULL;
}

void *reciver_thread(void *arg) {
  (void)arg;
  uint8_t buffer[BUFFER_SIZE];
  ssize_t bytesRead;

  while (1) {
    bytesRead = read(client.socket, buffer, 1);
    if (bytesRead <= 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        usleep(1000);
        continue;
      }
      perror("read");
      break;
    }

    uint8_t type = buffer[0];
    if (type == 0) {
      bytesRead = read(client.socket, buffer, 6);
      if (bytesRead != 6) {
        perror("Error reading 6 bytes");
        break;
      }

      uint32_t ip;
      memcpy(&ip, buffer, sizeof(ip));
      struct in_addr ip_addr;
      ip_addr.s_addr = ip;
      char ipStr[INET_ADDRSTRLEN];
      inet_ntop(AF_INET, &ip_addr, ipStr, INET_ADDRSTRLEN);

      uint16_t port;
      memcpy(&port, buffer + 4, sizeof(port));
      port = ntohs(port);

      char message[BUFFER_SIZE];
      size_t totalReceived = 0;
      int y = 0;
      counter(y);
      if (DEBUG) {
        printf("I am here before checking recived bytes");
      }
      while (totalReceived < BUFFER_SIZE - 1) {
        bytesRead = read(client.socket, buffer, 1);
        if (bytesRead <= 0) {
          if (errno == EAGAIN || errno == EWOULDBLOCK) {
            usleep(1000);
            continue;
          }
          perror("Reading error in reciver Func");
          if (DEBUG) {
            printf("I am here before breaking while in while");
          }
          break;
        }
        message[totalReceived++] = buffer[0];
        if (buffer[0] == '\n') {
          break;
        }
      }
      message[totalReceived++] = '\0';

      if (DEBUG) {
        printf("I am here before printing client");
      }

      int z = 0;
      counter(z);

      printf("%-15s%-10u%s", ipStr, port, message);
      fprintf(client.log_file, "%-15s%-10u%s", ipStr, port, message);
      fflush(client.log_file);
    } else if (type == 1) {
      printf("Termination Recived.Exiting...\n");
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
