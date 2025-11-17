#include <sys/types.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <ctype.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <arpa/inet.h>     /* inet_ntoa */
#include <netdb.h>         /* gethostname */
#include <netinet/in.h>    /* struct sockaddr_in */

#include "commands.h"
#include "io_helpers.h"


typedef struct BgProcess{  // Linked list for bg processes
    int pid;
    int job_number;
    char command[MAX_STR_LEN];
    struct BgProcess *next;
} BgProcess;

static BgProcess *bg_head = NULL;  // Head of list (also the newest process)
static int job_count = 0;

static int server_socket = -1;  // Track the server socket
static fd_set active_fds;  // Set of active file descriptors
static int max_fd = -1;  // Max file descriptor number
static int server_pid = -1;  // Pid of child running server

typedef struct {
    int fd;
    int id;
    struct sockaddr_in addr;
} ClientInfo;

static ClientInfo *clients_arr = NULL;  // Array to track clients
static int num_clients = 0;  // Total number of active clients
static int client_seq_count = 1;  // For client ids
static int sigint_received = 0;  // Sigint flag

// Helper to remove background operand from command line
// Prereq: must be in form "... & "
void remove_bg_operand(char **command) {
    int i = strlen(*command);
    int found_amp = 0;
    while (i >= 0) {
        if ((*command)[i] == '&') {
            found_amp = 1;
            (*command)[i] = '\0';
        }
        if (isspace((*command)[i])) {
            (*command)[i] = '\0';
        }
        i--;
        if (found_amp) {  // Breaks upon finding the &
            break;
        }
	}
	while (isspace((*command)[i])) {
		(*command)[i] = '\0';
		i--;
	}
}

// Function to add a background process and print a message
// Return: 0 on success, 1 failure
ssize_t add_bg_process(int pid, char *command) {
    BgProcess *new_process = (BgProcess *)malloc(sizeof(BgProcess));
    if (new_process == NULL) {
        display_error("ERROR: Malloc failed for background process\n", "");
        return -1;
    }
    job_count++;
    char *str = strdup(command);
    remove_bg_operand(&str);

    new_process->pid = pid;
    new_process->job_number = job_count;
    strcpy(new_process->command, str);
    free(str);
    new_process->command[MAX_STR_LEN - 1] = '\0';
    new_process->next = (struct BgProcess *)bg_head;
    bg_head = new_process;

    char msg[200];
    sprintf(msg, "[%d] %d", new_process->job_number, new_process->pid);
    display_message(msg);
    display_message("\n");
    return 0;
}

// Function to check for complete background processes and print a message
// Return: 0 on success, -1 on failure
ssize_t clean_bg_processes() {
    BgProcess *curr = bg_head;
    BgProcess *prev = NULL;

    while (curr != NULL) {
		int status;
		int result = waitpid(curr->pid, &status, WNOHANG);

		if (result == -1) {
			display_error("ERROR: waitpid failed for background process\n", "");
			return -1;
		}

		if (result > 0) {  // Process complete
			char msg[200];
			sprintf(msg, "[%d]+  Done %s\n",curr->job_number, curr->command);
			display_message(msg);
			job_count--;

			if (prev == NULL) {
				bg_head = curr->next;
			}
			else{
				prev->next = curr->next;
			}

			BgProcess *temp = curr;
			curr = curr->next;
			free(temp);
		}
		else {  // Process still running return==0
			prev=curr;
			curr = curr->next;
    	}
    }
    return 0;
}


/* Helper to execute ls function with given flags
 * Return: 0 on success, -1 on failure
 */
ssize_t execute_ls(char *path, int recursive, int depth, char *filter){

    if ((recursive == 1) && (depth == 0)) {  // Treat depth 0 as normal ls
        recursive = 0;
    }

    DIR *dir = opendir(path);
    if (dir == NULL){
        display_error("ERROR: Invalid path\n","");
        return -1;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL){
        if (filter != NULL){  // Filter active
            if (strstr(entry->d_name, filter) != NULL) {
                display_message(entry->d_name);
                display_message("\n");
            }
        }
        else {  // No filter
            display_message(entry->d_name);
            display_message("\n");
        }

        // Recursive
        if ((recursive == 1) && (depth > 1 || depth == -1) && (entry->d_type == DT_DIR) &&
            (strcmp(entry->d_name, ".") != 0) && strcmp(entry->d_name, "..") != 0) {  // Do not run recursion on "." or ".."

            char new_path[PATH_MAX];
            size_t written = snprintf(new_path, sizeof(new_path), "%s/%s", path, entry->d_name);

            if (written >= sizeof(new_path)) {  // Check if truncation occured on path
                display_error("ERROR: Path too long: ", new_path);
                display_error("\n","");
                closedir(dir);
                return -1;
            }

            if (depth > 0){
                ssize_t err = execute_ls(new_path, recursive, depth - 1, filter);
                if (err == -1) {  // Recursive call failed
                    closedir(dir);
                    return -1;
                }
            }
            if (depth == -1) {
                ssize_t err2 = execute_ls(new_path, recursive, -1, filter);
                if (err2 == -1) {  // Recursive call failed
                    closedir(dir);
                    return -1;
                }
            }
        }
    }
    closedir(dir);
    return 0;
}

// Helper to check if stdin closed
int is_stdin_closed() {
    int chr = fgetc(stdin);  // Read single character
    if (chr == EOF) {
        return 1;  // stdin is closed
    }
    ungetc(chr, stdin);  // Undo the read
    return 0;  // stdin is open
}

/* Lists files and directories
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_ls(char **tokens){
    char *path = ".";  // Default path to current directory
    int path_set = 0;  // Tracking if depth has been set already (only 1 path allowed)
    int recursive = 0;
    int depth = -1;  // -1 no limit
    int depth_set = 0;  // Tracking if depth has been set already (if more than 1 flag, all must have same value)
    char *filter = NULL;
    int filter_set = 0;  // Tracking if filter has been set already (if more than 1 flag, all must have same value)


    // Parsing for flags and path
    for (int i = 1; tokens[i] != NULL; i++) {
        if (strcmp(tokens[i], "--rec") == 0) {  // Recursive flag
            recursive = 1;
        }
        else if (strcmp(tokens[i], "--d") == 0) {  // Depth flag
            if (tokens[i + 1] != NULL) {
                char *endchr;
                int newDepth = strtol(tokens[i + 1], &endchr, 10);
                if (*endchr != '\0') {
                    display_error("ERROR: Depth value must be an integer: ", tokens[i + 1]);
                    display_error("\n","");
                    return -1;
                }
                if (newDepth < 0) {
                    display_error("ERROR: Depth value cannot be negative: ", tokens[i + 1]);
                    display_error("\n","");
                    return -1;
                }
                if ((depth_set == 1) && (newDepth != depth)) {
                    display_error("ERROR: Conflicting depth values provided\n", "");
                    return -1;
                }
                depth = newDepth;
                depth_set = 1;
                i++;  // Skip over depth value in for loop
            }
            else {
                display_error("ERROR: Missing depth value after --d\n", "");
                return -1;
            }
        }
        else if (strcmp(tokens[i], "--f") == 0) {  // Filter flag
            if (tokens[i + 1] != NULL) {
                char *newFilter = tokens[i + 1];
                if ((filter_set == 1) && (strcmp(newFilter,filter) != 0)) {
                    display_error("ERROR: Conflicting filter values provided\n", "");
                    return -1;
                }
                filter = newFilter;
                filter_set = 1;
                i++;  // Skip over filter substring
            }
            else {
                display_error("ERROR: Missing filter string after --f\n", "");
                return -1;
            }
        }
        else {
            if (path_set == 1) {
                display_error("ERROR: Too many arguments: ls takes a single path\n", "");
                return -1;
            }
            path = tokens[i];
            path_set = 1;
        }
    }

    if ((depth_set == 1) && (recursive == 0)) {
        display_error("ERROR: --d must be used with --rec\n", "");
        return -1;
    }

    return execute_ls(path, recursive, depth, filter);
}


/* Changes directory
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_cd(char **tokens) {
    if (tokens[1] == NULL) {
        display_error("ERROR: No input path provided\n", "");
        return -1;
    }
    if (tokens[2] != NULL) {
        display_error("ERROR: Too many arguments: cd takes a single path\n", "");
        return -1;
    }
    char *path = tokens[1];

    // Special cases
    if (strcmp(path, "...") == 0) {
        return chdir("../..");
    }
    if (strcmp(path, "....") == 0) {
        return chdir("../../..");
    }

    // Regular case
    if (chdir(path) != 0) {
        display_error("ERROR: Invalid path\n", "");
        return -1;
    }

    return 0;
}


/* Displays file contents
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_cat(char **tokens) {

    if (tokens[2] != NULL) {  // More than 1 path
        display_error("ERROR: Too many arguments: cat takes a single file\n", "");
        return -1;
    }

    FILE *file = stdin;  // stdin defualt file

    if (tokens[1] != NULL) {  // Path provided
        char *path = tokens[1];
        file = fopen(path, "r");

        if (file == NULL) {
            display_error("ERROR: Cannot open file\n", "");
            return -1;
        }
    }
    else {  // No path, stdin used
        if (is_stdin_closed()) {
            display_error("ERROR: No input source provided\n", "");
            return -1;
        }
    }

    char buf[100];

    while (fgets(buf, sizeof(buf), file)) {
        display_message(buf);
    }

	if (tokens[1] != NULL) {  // Only closes if there was input path
    	fclose(file);
    }
    return 0;
}


/* Counts words, characters, and lines in a file
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_wc(char **tokens) {
    if (tokens[2] != NULL) {
        display_error("ERROR: Too many arguments: wc takes a single file\n", "");
        return -1;
    }

    int word_count = 0;
    int char_count = 0;
    int newline_count = 0;

    int word_active=0;
    int chr;

    FILE *file = stdin;  // stdin default file

    if (tokens[1] != NULL) {  // Path provided
        file = fopen(tokens[1], "r");

        if (file == NULL) {
            display_error("ERROR: Cannot open file\n", "");
            return -1;
        }
	}
	else {  // No path, stdin used
		if (is_stdin_closed()) {
			display_error("ERROR: No input source provided\n", "");
			return -1;
        }
	}

    while ((chr=fgetc(file)) != EOF) {
        char_count++;
        if (chr == '\n') {
            newline_count++;
        }
        if (isspace(chr)) {  // Whitepace character
            word_active = 0;
        }
        else if (word_active == 0) {  // Beginning character of a new word
            word_active = 1;
            word_count++;
        }
    }

    if (tokens[1] != NULL) {  // Only closes if there was input path
    	fclose(file);
    }

    char buffer[128];
    sprintf(buffer, "word count %d\n", word_count);
    display_message(buffer);
    sprintf(buffer, "character count %d\n", char_count);
    display_message(buffer);
    sprintf(buffer, "newline count %d\n", newline_count);
    display_message(buffer);

    return 0;
}

// List process names and ids for all processes launched by this shell
// Return: 0 on success, -1 failure
ssize_t cmd_ps(char **tokens) {
    if (tokens[1] != NULL) {
        display_error("ERROR: ps takes no arguments\n","");
        return -1;
    }
    BgProcess *curr = bg_head;

    char msg[200];
    msg[199] = '\0';
    char *cmd_cpy;
    char *cmds[MAX_STR_LEN];
    while (curr != NULL) {  // Iterate until second last process
        cmd_cpy = strdup(curr->command);
        tokenize_input(cmd_cpy,cmds);
        sprintf(msg, "%s %d\n", cmds[0],curr->pid);
        display_message(msg);
        curr = curr->next;
        free(cmd_cpy);
    }
    return 0;
}

// Helper to check if a background process has pid
// Return: 1 on match, 0 no matches
int check_pid_bgprocess(int pid) {
	BgProcess *curr = bg_head;
    if (curr == NULL) {
        return 0;
    }
    while (curr != NULL) {
        if (curr->pid == pid) {
            return 1;
        }
        curr = curr->next;
    }
	return 0;
}


// Helper to check if a pid is a process
// Return: 1 if pid exists, 0 if pid doesnt, -1 for other error.
int is_valid_pid(pid_t pid) {
    if (kill(pid, 0) == 0) {
        return 1;  // PID exists
    }
    if (errno == ESRCH) {
        return 0;  // PID does not exist
    }
    return -1;
}

// Check if a signal is valid
// Return: 1 on valid, 0 on invalid
int is_valid_signal(int signum) {
    if (signum == 0) {
    	return 1;
    }
    if (signum < 0) {
        return 0;
    }

    struct sigaction sa;
    if (sigaction(signum, NULL, &sa) == -1) {  // sigaction fails
        if (errno == EINVAL) {  // Invalid signal detected
            return 0;
        }
    }
    return 1;
}

// Send signal number signum to the process with id pid
// Return: 0 on success, -1 on failure
ssize_t cmd_kill(char **tokens) {
    if (tokens[1] == NULL) {  // No pid provided ("kill")
        display_error("ERROR: The process does not exist\n", "");
        return -1;
    }
    if (tokens[2] != NULL) {
    	if (tokens[3] != NULL) {  // Too many arguments ("kill arg1 arg2 arg3 ...")
        	display_error("ERROR: Invalid signal specified\n", "");
        	return -1;
    	}
    }

    char *end_ptr;
    int pid = strtol(tokens[1], &end_ptr, 10);
    if (*end_ptr != '\0' || pid <= 0) {  // Non-integer pid
        display_error("ERROR: The process does not exist\n", "");
        return -1;
    }
    if (is_valid_pid(pid)==0 || is_valid_pid(pid)==-1) {
        display_error("ERROR: The process does not exist\n", "");
        return -1;
    }

    int sig_num = SIGTERM;
    if (tokens[2] != NULL) {
        sig_num = strtol(tokens[2], &end_ptr, 10);
        if (*end_ptr != '\0') {  // Non-integer signal
            display_error("ERROR: Invalid signal specified\n", "");
            return -1;
        }
    }
    if (is_valid_signal(sig_num)) {
        if (kill(pid, sig_num) == -1){
            display_error("ERROR: Kill failed\n", "");
            return -1;
		}
        return 0;
    }
    display_error("ERROR: Invalid signal specified\n", "");
    return -1;
}

// Helper to add new client
void add_client (int fd, struct sockaddr_in client_addr) {
    ClientInfo *temp = realloc(clients_arr, (num_clients + 1) * sizeof(ClientInfo));
    if (temp == NULL) {
        display_error("ERROR: realloc failed for new client\n", "");
        close(fd);
        return;
    }
    clients_arr = temp;  // Only assign after realloc works
    num_clients++;

    clients_arr[num_clients-1].fd = fd;
    clients_arr[num_clients-1].id = client_seq_count;
    clients_arr[num_clients-1].addr = client_addr;
    client_seq_count++;

    FD_SET(fd, &active_fds);
    if (fd > max_fd) {
        max_fd = fd;
    }
    return;
}

// Helper to remove client
void remove_client (int fd) {
    for (int i = 0; i < num_clients; i++) {
        if (clients_arr[i].fd == fd) {
            close(fd);
            FD_CLR(fd, &active_fds);

            clients_arr[i].fd = -1;

            if (fd == max_fd) {
                max_fd = server_socket;
                for (int j = 0; j < num_clients; j++) {
                    if (clients_arr[j].fd > max_fd) {
                        max_fd = clients_arr[j].fd;  // Change max_fd to next highest after removal
                    }
                }
            }
            num_clients--;
            break;
        }
    }
}

// Helper to handle connections to the server
void handle_connection(int server_fd) {
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    int client_fd = accept(server_fd, (struct sockaddr *) &client_addr, &client_len);
    if (client_fd == -1) {
        display_error("ERROR: Accept failed\n", "");
        return;
    }
    add_client(client_fd, client_addr);
}

// Helper to get client id
// Return: cliend id on success, -1 if it is not client
int get_client_id(int fd) {
    for (int i = 0; i < num_clients; i++) {
        if (clients_arr[i].fd == fd) {
            return clients_arr[i].id;
        }
    }
    return -1;
}

// Helper to handle client messages
void handle_client_message(int client_fd) {
    if (client_fd == -1) {
        return;  // Do nothing if client was removed.
    }
    char buffer[MAX_STR_LEN];
    ssize_t bytes_read = read(client_fd, buffer, sizeof(buffer) - 1);
    char msg[8 + 20 + MAX_STR_LEN];  // 8 for "client: " and 20 for # shich stores up to id 20 digits
    buffer[bytes_read] = '\0';

    if (bytes_read == -1) {
        // Read error
        display_error("ERROR: Read failed\n", "");
        remove_client(client_fd);
        return;
    }

    if (bytes_read == 0) {
        // End of input stream (Client disconnect)
        remove_client(client_fd);
        return;
    }
    if (strcmp(buffer, "\\connected\n") == 0) {  // "\connected" entered by client
        snprintf(msg, sizeof(msg), "%d\n", num_clients);
        msg[sizeof(msg) - 1] = '\0';
        write(client_fd, msg, strlen(msg));
        return;
    }

    int client_id = get_client_id(client_fd);
    snprintf(msg, sizeof(msg), "client%d: %s", client_id, buffer);
    msg[sizeof(msg) - 1] = '\0';
    write(STDOUT_FILENO, msg, strlen(msg));

    for (int i = 0; i < num_clients; i++) {
        if (clients_arr[i].id != -1) {  // Send to ALL clients that are ACTIVE
        	write(clients_arr[i].fd, msg, strlen(msg));
    	}
    }
}

ssize_t cmd_start_server(char **tokens) {
    if (tokens[1] == NULL) {
        display_error("ERROR: No port provided\n", "");
        return -1;
    }
    if (tokens[2] != NULL) {
        display_error("ERROR: start-server only takes one arguement\n", "");
        return -1;
    }
    char *end_ptr;
    int port_num = strtol(tokens[1], &end_ptr, 10);
    if (*end_ptr != '\0' || port_num <= 0) {
        display_error("ERROR: Invalid port provided\n", "");
        return -1;
    }

    struct sockaddr_in server_addr;

    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        display_error("ERROR: Could not create socket\n", "");
        return -1;
    }

    // Allowing reuse
    int opt = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        display_error("ERROR: Could not set socket options\n", "");
        close(server_socket);
        server_socket = -1;
        return -1;
    }

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port_num);

    if (bind(server_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        display_error("ERROR: Could not bind socket\n", "");
        close(server_socket);
        return -1;
    }

    if (listen(server_socket, 15) < 0) {  // backlog of 15
        display_error("ERROR: Could not listen on socket\n", "");
        close(server_socket);
        return -1;
    }

    FD_ZERO(&active_fds);
    FD_SET(server_socket, &active_fds);
    max_fd = server_socket;

    int pid = fork();
    if (pid < 0) {
        display_error("ERROR: Server fork failed\n", "");
        close(server_socket);
        return -1;
    }

    if (pid == 0) {  // Child
        while (1) {
            fd_set read_fds = active_fds;  // Copy to remove select's modifications

            int ret = select(max_fd + 1, &read_fds, NULL, NULL, NULL);

            if (ret == -1) {
                display_error("ERROR: Select failed\n", "");
                exit(1);
            }
            if (ret == 0) {
                continue;  // Nothing ready yet
            }

            // Atleast one client ready for reading
            for (int fd = 0; fd <= max_fd; fd++) {
                if (FD_ISSET(fd, &read_fds)) {
                    if (fd == server_socket) {
                        handle_connection(server_socket);
                    }
                    else {
                        handle_client_message(fd);
                    }
                }
            }
        }
    }
    // Parent
    server_pid = pid;
    return 0;
}


ssize_t cmd_close_server(char **tokens) {
    if (server_socket == -1) {
        return 0;  // No server active, do nothing
    }
    (void)tokens;

    for (int i = 0; i < num_clients; i++) {
        if (clients_arr[i].fd != -1) {
            close(clients_arr[i].fd);
            FD_CLR(clients_arr[i].fd, &active_fds);
        }
    }
    close(server_socket);
    FD_CLR(server_socket, &active_fds);
    free(clients_arr);
    clients_arr = NULL;
    if (server_pid > 0) {
        kill(server_pid, SIGTERM);
    }

    server_socket = -1;
    max_fd = -1;
    client_seq_count = 1;
    server_pid = -1;
    FD_ZERO(&active_fds);

    return 0;
}

ssize_t cmd_send(char **tokens) {
    if (tokens[1] == NULL) {
        display_error("ERROR: No port provided\n", "");
        return -1;
    }
    if (tokens[2] == NULL) {
        display_error("ERROR: No hostname provided\n", "");
        return -1;
    }
    char *end_ptr;
    int port_num = strtol(tokens[1], &end_ptr, 10);
    if (*end_ptr != '\0' || port_num <= 0) {
        display_error("ERROR: Invalid port provided\n", "");
        return -1;
    }
    char *hostname = tokens[2];

    char message[MAX_STR_LEN+2] = "";  // 127 characters + \r + \n + \0
    size_t remaining_space = MAX_STR_LEN - 1;
    for (size_t i = 3; tokens[i] != NULL && remaining_space > 0; i++) {
        size_t token_len = strlen(tokens[i]);
        if (token_len > remaining_space) {
            strncat(message, tokens[i], remaining_space);
            remaining_space = 0;
        }
        else {
            strncat(message, tokens[i], token_len);
            remaining_space -= token_len;
        }
        if (tokens[i+1] != NULL && remaining_space > 1) {
            strcat(message, " ");
            remaining_space--;
        }
    }
    strcat(message, "\r\n\0");  // Safe as we confirm atleast 3 spots reserved

    // Create the socket FD.
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd == -1) {
        display_error("ERROR: socket failed\n", "");
        return -1;
    }

    // Set the IP and port of the server to connect to.
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_port = htons(port_num);
    if (inet_pton(AF_INET, hostname, &server.sin_addr) < 1) {
        display_error("ERROR: inet_pton failed\n", "");
        close(sock_fd);
        return -1;
    }

    // Connect to the server.
    if (connect(sock_fd, (struct sockaddr *)&server, sizeof(server)) == -1) {
        display_error("ERROR: connect failed\n","");
        close(sock_fd);
        return -1;
    }

    if (write(sock_fd, message, strlen(message)) == -1) {
        display_error("ERROR: write failed\n", "");
        close(sock_fd);
        return -1;
    }
    close(sock_fd);
    return 0;
}

void handle_sigint(int sig) {
    (void)sig;
    sigint_received = 1;
    return;
}

ssize_t cmd_start_client(char **tokens) {
    if (tokens[1] == NULL) {
        display_error("ERROR: No port provided\n", "");
        return -1;
    }
    if (tokens[2] == NULL) {
        display_error("ERROR: No hostname provided\n", "");
        return -1;
    }
    if (tokens[3] != NULL) {
        display_error("ERROR: start-client only takes 2 arguments\n", "");
        return -1;
    }
    char *end_ptr;
    int port_num = strtol(tokens[1], &end_ptr, 10);
    if (*end_ptr != '\0' || port_num <= 0) {
        display_error("ERROR: Invalid port provided\n", "");
        return -1;
    }
    char *hostname = tokens[2];

    // Create the socket FD.
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd == -1) {
        display_error("ERROR: socket failed\n", "");
        return -1;
    }

    // Set the IP and port of the server to connect to.
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_port = htons(port_num);
    if (inet_pton(AF_INET, hostname, &server.sin_addr) < 1) {
        display_error("ERROR: inet_pton failed\n", "");
        close(sock_fd);
        return -1;
    }

    // Connect to the server.
    if (connect(sock_fd, (struct sockaddr *)&server, sizeof(server)) == -1) {
        display_error("ERROR: connect failed\n","");
        close(sock_fd);
        return -1;
    }

    signal(SIGINT, handle_sigint);

    char buffer[MAX_STR_LEN];  // 126 characters + \n + \0

    fd_set fdset;
    FD_ZERO(&fdset);
    FD_SET(sock_fd, &fdset);
    FD_SET(STDIN_FILENO, &fdset);
    fd_set basket;
    basket = fdset;

    while (1) {
        int ret = select(sock_fd + 1, &fdset, NULL, NULL, NULL);
        if (ret < 0) {
            if (sigint_received) {
                close(sock_fd);
                sigint_received = 0;
                return 0;
            }
            display_error("ERROR: select failed\n", "");
            close(sock_fd);
            return -1;
        }
        if (FD_ISSET(STDIN_FILENO, &fdset)) {  // Data in STDIN
            ssize_t bytes_read = read(STDIN_FILENO, buffer, MAX_STR_LEN-1);
            if (bytes_read == -1) {
                display_error("ERROR: read failed\n", "");
                close(sock_fd);
                return -1;
            }
            if (bytes_read == 0) {  // EOF (Ctrl+D)
                close(sock_fd);
                return 0;
            }
            if (bytes_read == MAX_STR_LEN-1) {  // Buffer filled
                if (buffer[bytes_read-1] != '\n') {  // Incomplete line => input too long
                    display_error("ERROR: Input message is too long\n", "");

                    // Flush rest of input
                   	char excess;
                    if (read(STDIN_FILENO, &excess, 1) == -1) {
                        display_error("ERROR: read failed\n", "");
                        close(sock_fd);
                        return -1;
                    }
                    while (excess != '\n') {
                        if (read(STDIN_FILENO, &excess, 1) == -1) {
                            display_error("ERROR: read failed\n", "");
                            close(sock_fd);
                            return -1;
                        }
                    }
                    continue;
                }
            }
            buffer[bytes_read] = '\0';
            write(sock_fd, buffer, bytes_read);
        }
        if (FD_ISSET(sock_fd, &fdset)) {  // Data from server
            ssize_t bytes_read = read(sock_fd, buffer, MAX_STR_LEN-1);  // -1 for null terminator
            if (bytes_read == -1) {
                display_error("ERROR: read failed\n", "");
                close(sock_fd);
                return -1;
            }
            buffer[bytes_read] = '\0';
            display_message(buffer);
        }
        fdset = basket;
    }
    return 0;
}