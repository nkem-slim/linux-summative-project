#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>

#define PORT 9000
#define BUFFER_SIZE 256
#define MAX_EVENTS 3
#define MAX_VALID_STUDENTS 6

// list of registered students ids allowed to authenticate
const char* valid_student_ids[MAX_VALID_STUDENTS] = {"S1001", "S1002", "S1003", "S1004", "S1005", "S1006"};

typedef struct {
    int event_id;
    char event_name[64];
    int capacity;
    int registered_count;
} Event;

// the three university events
Event events[MAX_EVENTS] = {
    {101, "AI Workshop", 5, 0},
    {102, "Cybersecurity Seminar", 4, 0},
    {103, "Research Conference", 6, 0}
};

// registered_students[i][j] = 1 if valid_student_ids[i] already registered for events[j]
int registered_students[MAX_VALID_STUDENTS][MAX_EVENTS] = {0};

// protects events[].registered_count and registered_students[][], since a registration attempt must check and update both together atomically
pthread_mutex_t data_mutex = PTHREAD_MUTEX_INITIALIZER;

// protects the connected client counter, printed so the server console shows how many students are connected at once
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
int connected_clients = 0;

// reads one '\n'-terminated line from a socket, one byte at a time, since TCP is a byte stream and a single recv() is not guaranteed to return a whole line. returns
// the number of bytes read, 0 on clean disconnect, or a negative value on error
int read_line(int fd, char* buffer, int size)
{
    int i = 0;
    int n;
    char c;

    while(i<size - 1)
    {
        n = recv(fd, &c, 1, 0);
        if(n <= 0)
        {
            return n;
        }
        if(c == '\n')
        {
            break;
        }
        buffer[i] = c;
        i++;
    }
    buffer[i]= '\0';
    return i;
}

// appends '\n' and sends a line to the client
