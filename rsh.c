// rsh.c - Joshua Dreesman
// Restricted shell with a sendmsg command that sends a message to another user through the server.

#include <stdio.h>
#include <stdlib.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <pthread.h>

#define N 13

extern char **environ;
char uName[20];

char *allowed[N] = {"cp","touch","mkdir","ls","pwd","cat","grep","chmod","diff","cd","exit","help","sendmsg"};

struct message {
	char source[50];
	char target[50]; 
	char msg[200];
};

void terminate(int sig) {
        printf("Exiting....\n");
        fflush(stdout);
        exit(0);
}

void sendmsg (char *user, char *target, char *msg) {
	// put the three strings into a message struct and write the whole struct to the server's FIFO
	// the server reads it there and passes it on to the target user
	struct message req;
	int server;

	// zero the struct first so each field still ends in '\0' when strncpy has to cut a long string
	memset(&req, 0, sizeof(struct message));
	strncpy(req.source, user, sizeof(req.source) - 1);
	strncpy(req.target, target, sizeof(req.target) - 1);
	strncpy(req.msg, msg, sizeof(req.msg) - 1);

	server = open("serverFIFO", O_WRONLY);
	if (server < 0) {
		perror("serverFIFO");
		return;
	}
	write(server, &req, sizeof(struct message));
	close(server);
}

void* messageListener(void *arg) {
	// runs in its own thread and prints every message that shows up in this user's FIFO
	struct message incoming;
	int fifo;

	// the FIFO is opened for reading and writing so this process also counts as a writer,
	// which is the same job dummyfd does in the server
	// with no writer left, read would return 0 right away every time the server closes its end
	fifo = open(uName, O_RDWR);
	if (fifo < 0) {
		// this user has no FIFO, so no messages can come in
		perror(uName);
		pthread_exit((void*)0);
	}

	while (1) {
		// the server always writes one whole message struct, anything else is skipped
		if (read(fifo, &incoming, sizeof(struct message)) != sizeof(struct message)) continue;

		printf("Incoming message from %s: %s\n", incoming.source, incoming.msg);
	}

	pthread_exit((void*)0);
}

int isAllowed(const char*cmd) {
	int i;
	for (i=0;i<N;i++) {
		if (strcmp(cmd,allowed[i])==0) {
			return 1;
		}
	}
	return 0;
}

int main(int argc, char **argv) {
    pid_t pid;
    char **cargv; 
    char *path;
    char line[256];
    int status;
    posix_spawnattr_t attr;

    if (argc!=2) {
	printf("Usage: ./rsh <username>\n");
	exit(1);
    }
    signal(SIGINT,terminate);

    strcpy(uName,argv[1]);

    // start the listener thread so incoming messages get printed while this loop waits for commands
    pthread_t listener;
    pthread_create(&listener, NULL, messageListener, NULL);

    while (1) {

	fprintf(stderr,"rsh>");

	if (fgets(line,256,stdin)==NULL) continue;

	if (strcmp(line,"\n")==0) continue;

	line[strlen(line)-1]='\0';

	char cmd[256];
	char line2[256];
	strcpy(line2,line);
	strcpy(cmd,strtok(line," "));

	if (!isAllowed(cmd)) {
		printf("NOT ALLOWED!\n");
		continue;
	}

	if (strcmp(cmd,"sendmsg")==0) {
		// the first word after sendmsg is the target user
		char *target = strtok(NULL, " ");
		if (target == NULL) {
			printf("sendmsg: you have to specify target user\n");
			continue;
		}

		// everything after the target is the message
		char *word = strtok(NULL, " ");
		if (word == NULL) {
			printf("sendmsg: you have to enter a message\n");
			continue;
		}

		// strtok split the message into words, so put them back together with one space between them
		// msg is as big as line, so the words can never run past the end of it
		char msg[256];
		strcpy(msg, word);
		word = strtok(NULL, " ");
		while (word != NULL) {
			strcat(msg, " ");
			strcat(msg, word);
			word = strtok(NULL, " ");
		}

		sendmsg(uName, target, msg);
		continue;
	}

	if (strcmp(cmd,"exit")==0) break;

	if (strcmp(cmd,"cd")==0) {
		char *targetDir=strtok(NULL," ");
		if (strtok(NULL," ")!=NULL) {
			printf("-rsh: cd: too many arguments\n");
		}
		else {
			chdir(targetDir);
		}
		continue;
	}

	if (strcmp(cmd,"help")==0) {
		printf("The allowed commands are:\n");
		for (int i=0;i<N;i++) {
			printf("%d: %s\n",i+1,allowed[i]);
		}
		continue;
	}

	cargv = (char**)malloc(sizeof(char*));
	cargv[0] = (char *)malloc(strlen(cmd)+1);
	path = (char *)malloc(9+strlen(cmd)+1);
	strcpy(path,cmd);
	strcpy(cargv[0],cmd);

	char *attrToken = strtok(line2," "); /* skip cargv[0] which is completed already */
	attrToken = strtok(NULL, " ");
	int n = 1;
	while (attrToken!=NULL) {
		n++;
		cargv = (char**)realloc(cargv,sizeof(char*)*n);
		cargv[n-1] = (char *)malloc(strlen(attrToken)+1);
		strcpy(cargv[n-1],attrToken);
		attrToken = strtok(NULL, " ");
	}
	cargv = (char**)realloc(cargv,sizeof(char*)*(n+1));
	cargv[n] = NULL;

	// Initialize spawn attributes
	posix_spawnattr_init(&attr);

	// Spawn a new process
	if (posix_spawnp(&pid, path, NULL, &attr, cargv, environ) != 0) {
		perror("spawn failed");
		exit(EXIT_FAILURE);
	}

	// Wait for the spawned process to terminate
	if (waitpid(pid, &status, 0) == -1) {
		perror("waitpid failed");
		exit(EXIT_FAILURE);
	}

	// Destroy spawn attributes
	posix_spawnattr_destroy(&attr);

    }
    return 0;
}
