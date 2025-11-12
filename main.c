#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>

#define MAX_PKT_LEN 32

typedef struct {
	int sock;
	pthread_mutex_t lock;
	unsigned char *buf;
	size_t buf_len;
	size_t data_len;
} connection_t;

void connection_init(connection_t *con, int sock_fd) {
	con->sock = sock_fd;
	pthread_mutex_init(&con->lock, NULL);
	con->buf = malloc(MAX_PKT_LEN);
	con->buf_len = MAX_PKT_LEN;
	con->data_len = 0;
}


void *listener(void *ptr) {
	connection_t *con = (connection_t *)ptr;
	unsigned char buf[MAX_PKT_LEN] = {0};
	size_t recv_len = 0;

	for(int i = 0; i < 2; i++) {
		// Block while waiting for traffic
		recv_len = recv(con->sock, buf, MAX_PKT_LEN - 1, 0);
		
		// Acquire lock and update shared buffer
		pthread_mutex_lock(&con->lock);
		strncpy(con->buf, buf, recv_len);
		con->data_len = recv_len;
		pthread_mutex_unlock(&con->lock);
	}
	
	return NULL;
}

int main() {
	// Connection parameters
	int sock;
	struct sockaddr_in server_addr;
	char *server_ip = "127.0.0.1";
	int port = 8000;

	// Create IPv4 TCP socket
	sock = socket(AF_INET, SOCK_STREAM, 0);
	if (sock < 0 ) {
		perror("socket");
		exit(EXIT_FAILURE);
	}

	// Set target address
	memset(&server_addr, 0, sizeof(server_addr));
	server_addr.sin_family = AF_INET;
	server_addr.sin_port = htons(port); // Add port in network-byte order
	
	if (inet_pton(AF_INET, server_ip, &server_addr.sin_addr) <= 0) {
		perror("inet_pton");
		close(sock);
		exit(EXIT_FAILURE);
	}

	// Connect to target
	if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
		perror("connect");
		close(sock);
		exit(EXIT_FAILURE);
	}

	printf("Connected to %s:%d\n", server_ip, port);	

	// Init and startup listener thread
	pthread_t listener_tid;
	connection_t con;
	connection_init(&con, sock);
	pthread_create(&listener_tid, NULL, listener, &con);
	
	// Do some stuff while recv thread works
	int msg_count = 0;
	while(msg_count < 2) {
		while(1) {
			pthread_mutex_lock(&con.lock);
			if (con.data_len > 0) {
				// Print the message
				printf("\n\"%s\"\n", con.buf);
				
				// Triggered attack
				if (strcmp(con.buf, "TRIGGER\n") == 0) {
					send(con.sock, "ATTACK\n", 7, 0);
				}

				// Update message count
				msg_count++;

				// Empty the message
				con.data_len = 0;
				memset(con.buf, 0, con.buf_len);
				
				pthread_mutex_unlock(&con.lock);
				break;
			} else {
				// Print a progress msg and wait
				printf(".");
				fflush(stdout); // Flush so we print in real time
				pthread_mutex_unlock(&con.lock);
				usleep(100000); // 100ms
			}
		}
	}
	
	// Cleanup	
	pthread_join(listener_tid, NULL);
	pthread_mutex_destroy(&con.lock);
	free(con.buf);
	close(con.sock);

	return 0;
}

