#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define SERVER_IP "127.0.0.1"
#define PORT 9000
#define BUFFER_SIZE 256

// reads one '\n'-terminated line from the socket, same approach as the server
int read_line(int fd, char* buffer, int size)
{
    int i = 0;
    int n;
    char c;

    while(i < size - 1)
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

    buffer[i] = '\0';
    return i;
}

void send_line(int fd, const char* message)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, sizeof(buffer), "%s\n", message);
    send(fd, buffer, strlen(buffer), 0);
}

int main()
{
    int sock_fd;
    struct sockaddr_in server_addr;
    char buffer[BUFFER_SIZE];
    char student_id[BUFFER_SIZE];

    sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if(sock_fd < 0)
    {
        perror("socket");
        exit(1);
    }

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr);

    if(connect(sock_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0)
    {
        perror("connect");
        exit(1);
    }

    printf("Enter your student ID: ");
    fflush(stdout);
    fgets(student_id, sizeof(student_id), stdin);
    student_id[strcspn(student_id, "\n")] = '\0';

    send_line(sock_fd, student_id);

    read_line(sock_fd, buffer, sizeof(buffer));
    if(strcmp(buffer, "AUTH_OK") != 0)
    {
        printf("Authentication failed for student ID '%s'. Closing connection.\n", student_id);
        close(sock_fd);
        return 1;
    }

    printf("Authentication successful. Welcome, %s!\n", student_id);

    while(1)
    {
        // read and display the event list sent between EVENTS_BEGIN/EVENTS_END
        read_line(sock_fd, buffer, sizeof(buffer));

        printf("\nAvailable events:\n");
        printf("ID    Name                       Registered/Capacity\n");

        while(1)
        {
            read_line(sock_fd, buffer, sizeof(buffer));
            if(strcmp(buffer, "EVENTS_END") == 0)
            {
                break;
            }

            int event_id, registered, capacity;
            char name[128];
            sscanf(buffer, "%d|%127[^|]|%d|%d", &event_id, name, &registered, &capacity);
            printf("%-5d %-26s %d/%d\n", event_id, name, registered, capacity);
        }

        // read the prompt line sent by the server
        read_line(sock_fd, buffer, sizeof(buffer));
        printf("\n%s ", buffer);
        fflush(stdout);

        fgets(buffer, sizeof(buffer), stdin);
        buffer[strcspn(buffer, "\n")] = '\0';

        send_line(sock_fd, buffer);

        if(strcmp(buffer, "EXIT") == 0)
        {
            break;
        }

        read_line(sock_fd, buffer, sizeof(buffer));

        int event_id;
        char name[128];

        if(strncmp(buffer, "REG_OK", 6) == 0)
        {
            sscanf(buffer, "REG_OK|%d|%127[^\n]", &event_id, name);
            printf("Registration successful for event %d (%s).\n", event_id, name);
        }
        else if(strncmp(buffer, "REG_DUPLICATE", 13) == 0)
        {
            sscanf(buffer, "REG_DUPLICATE|%d|%127[^\n]", &event_id, name);
            printf("You have already registered for event %d (%s).\n", event_id, name);
        }
        else if(strncmp(buffer, "REG_FULL", 8) == 0)
        {
            sscanf(buffer, "REG_FULL|%d|%127[^\n]", &event_id, name);
            printf("Event %d (%s) is already full.\n", event_id, name);
        }
        else
        {
            printf("Invalid event selection.\n");
        }
    }

    // consume the final BYE message before closing
    read_line(sock_fd, buffer, sizeof(buffer));
    printf("\nRegistration session closed. Goodbye, %s.\n", student_id);

    close(sock_fd);
    return 0;
}
