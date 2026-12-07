// server.c - Joshua Dreesman
// Message server that reads sendmsg requests from serverFIFO and passes each one to the target user's FIFO.

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <signal.h>

struct message {
	char source[50];
	char target[50]; 
	char msg[200]; // message body
};

void terminate(int sig) {
	printf("Exiting....\n");
	fflush(stdout);
	exit(0);
}

int main() {
	int server;
	int target;
	int dummyfd;
	struct message req;
	signal(SIGPIPE,SIG_IGN);
	signal(SIGINT,terminate);
	server = open("serverFIFO",O_RDONLY);
	dummyfd = open("serverFIFO",O_WRONLY);

	while (1) {
		// read the next request from serverFIFO, every request is one whole message struct
		// the dummy writer opened above makes this wait when no rsh is sending anything
		if (read(server, &req, sizeof(struct message)) != sizeof(struct message)) continue;

		printf("Received a request from %s to send the message %s to %s.\n",req.source,req.msg,req.target);

		// the target user's FIFO has the same name as the user
		// open waits here until that user's rsh has the FIFO open for reading
		target = open(req.target, O_WRONLY);
		if (target < 0) {
			// there is no FIFO with that name, so there is nowhere to send the message
			perror(req.target);
			continue;
		}
		write(target, &req, sizeof(struct message));
		close(target);
	}
	close(server);
	close(dummyfd);
	return 0;
}

