#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 9000
#define BUFFER_SIZE 256
#define MAX_EVENTS 3
#define MAX_VALID_STUDENTS 6

// list of registered students ids allowed to authenticate
const char *valid_student_ids[MAX_VALID_STUDENTS] = {"S1001", "S1002", "S1003",
                                                     "S1004", "S1005", "S1006"};

typedef struct {
  int event_id;
  char event_name[64];
  int capacity;
  int registered_count;
} Event;

// the three university events
Event events[MAX_EVENTS] = {{101, "AI Workshop", 5, 0},
                            {102, "Cybersecurity Seminar", 4, 0},
                            {103, "Research Conference", 6, 0}};

// registered_students[i][j] = 1 if valid_student_ids[i] already registered for events[j]
int registered_students[MAX_VALID_STUDENTS][MAX_EVENTS] = {0};

// protects events[].registered_count and registered_students[][], since a registration attempt must check and update both together atomically
pthread_mutex_t data_mutex = PTHREAD_MUTEX_INITIALIZER;

// protects the connected client counter, printed so the server console shows how many students are connected at once
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
int connected_clients = 0;

// reads one '\n'-terminated line from a socket, one byte at a time, since TCP is a byte stream and a single recv() is not guaranteed to return a whole line. returns the number of bytes read, 0 on clean disconnect, or a negative value on error
int read_line(int fd, char *buffer, int size)
{
  int i = 0;
  int n;
  char c;

  while (i < size - 1) {
    n = recv(fd, &c, 1, 0);
    if (n <= 0)
    {
      return n;
    }
    if (c == '\n')
    {
      break;
    }
    buffer[i] = c;
    i++;
  }
  buffer[i] = '\0';
  return i;
}

// appends '\n' and sends a line to the client
void send_line(int df, const char *message)
{
  char buffer[BUFFER_SIZE];
  snprintf(buffer, sizeof(buffer), "%s\n", message);
  send(df, buffer, strlen(buffer), 0);
}

int find_student_index(const char *student_id)
{
  int i;
  for (i = 0; i < MAX_VALID_STUDENTS; i++)
  {
    if (strcmp(valid_student_ids[i], student_id) == 0)
    {
      return i;
    }
  }
  return -1;
}

int find_event_index(int event_id)
{
  int i;
  for (i = 0; i < MAX_EVENTS; i++)
  {
    if (events[i].event_id == event_id)
    {
      return i;
    }
  }
  return -1;
}

// sends the current event list, bracketed by EVENTS_BEGIN/EVENTS_END markers
void send_event_list(int client_fd)
{
  char line[BUFFER_SIZE];
  int i;

  send_line(client_fd, "EVENTS_BEGIN");

  // lock while reading registered_count so the snapshot sent to the client is consistent with whatever other threads are doing
  pthread_mutex_lock(&data_mutex);
  for (i = 0; i < MAX_EVENTS; i++)
  {
    snprintf(line, sizeof(line), "%d|%s|%d|%d", events[i].event_id,
             events[i].event_name, events[i].registered_count,
             events[i].capacity);
    send_line(client_fd, line);
  }
  pthread_mutex_unlock(&data_mutex);

  send_line(client_fd, "EVENTS_END");
}

// handles one connected client for its entire session, run on its own thread
void *handle_client(void *arg)
{
  int client_fd = *(int *)arg; // convert to integer and dereference (read)
  free(arg);

  char buffer[BUFFER_SIZE];
  char student_id[BUFFER_SIZE];
  int student_index;

  pthread_mutex_lock(&clients_mutex);
  connected_clients++;
  printf("Server: client connected (active clients: %d)\n", connected_clients);
  pthread_mutex_unlock(&clients_mutex);

  // first message from the client is its student id
  if (read_line(client_fd, student_id, sizeof(student_id)) <= 0)
  {
    goto disconnect;
  }

  student_index = find_student_index(student_id);
  if (student_index == -1)
  {
        printf("Server: authentication FAILED for '%s'\n", student_id);
        send_line(client_fd, "AUTH_FAIL");
        goto disconnect;
  }
    printf("Server: student %s authenticated\n", student_id);
    send_line(client_fd, "AUTH_OK");

    while (1)
    {
      send_event_list(client_fd);
      send_line(client_fd, "Enter event ID to register, or EXIT to quit:");

      int n = read_line(client_fd, buffer, sizeof(buffer));
      if (n <= 0)
      {
        // client dropped without sending EXIT, clean up the same as a normal exit
        printf("Server: student %s disconnected unexpectedly\n", student_id);
        goto disconnect;
      }

      if (strcmp(buffer, "EXIT") == 0)
      {
        break;
      }

      int event_id = atoi(buffer);
      int event_index = find_event_index(event_id);

      if (event_index == -1)
      {
        send_line(client_fd, "REG_INVALID");
        continue;
      }

      char response[BUFFER_SIZE];

      // the whole check-then-register sequence happens inside one lock, so if two students race for the last place, the second one to acquire the mutex sees registered_count already at capacity
      pthread_mutex_lock(&data_mutex);

      if (registered_students[student_index][event_index])
      {
        snprintf(response, sizeof(response), "REG_DUPLICATE|%d|%s", events[event_index].event_id, events[event_index].event_name);
      } else if (events[event_index].registered_count >= events[event_index].capacity)
      {
        snprintf(response, sizeof(response), "REG_FULL|%d|%s", events[event_index].event_id, events[event_index].event_name);
      } else
      {
        registered_students[student_index][event_index] = 1;
        events[event_index].registered_count++;
        snprintf(response, sizeof(response), "REG_OK|%d|%s", events[event_index].event_id, events[event_index].event_name);
        printf("Server: %s registered for event %d (%s) [%d/%d]\n", student_id, events[event_index].event_id, events[event_index].event_name, events[event_index].registered_count, events[event_index].capacity);
      }

      pthread_mutex_unlock(&data_mutex);

      send_line(client_fd, response);
    }

    send_line(client_fd, "BYE");

  disconnect:
    close(client_fd);

    pthread_mutex_lock(&clients_mutex);
    connected_clients--;
    printf("Server: client disconnected (active clients: %d)\n", connected_clients);
    pthread_mutex_unlock(&clients_mutex);

    return NULL;
}



int main()
  {
    int server_fd;
    int *client_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    pthread_t tid;
    int opt = 1;

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0)
    {
      perror("socket");
      exit(1);
    }

    // allow the port to be reused immediately after the server restarts
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    if(bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) <0)
    {
      perror("bind");
      exit(1);
    }

    if (listen(server_fd, 10) < 0)
    {
      perror("listen");
      exit(1);
    }

    printf("Server: listening on port %d\n", PORT);

    while (1)
    {
      client_fd = malloc(sizeof(int));
      *client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);

      if (*client_fd < 0)
      {
        perror("accept");
        free(client_fd);
        continue;
      }

      // detached: the server does not need to join a client thread its resources are freed automatically when it returns
      pthread_create(&tid, NULL, handle_client, client_fd);
      pthread_detach(tid);
    }

    close(server_fd);
    return 0;
}
