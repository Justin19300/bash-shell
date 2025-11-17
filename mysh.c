#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <sys/wait.h>
#include <regex.h>
#include <ctype.h>

#include "builtins.h"
#include "io_helpers.h"
#include "variables.h"

// Print all tokens for debugging
void print_all_tokens(char **tokens) {
    if (tokens == NULL || tokens[0] == NULL) {
        printf("[DEBUG] Tokens is NULL");
        return;
    }

    printf("[DEBUG] Tokens List START:\n");
    for (size_t i = 0; tokens[i] != NULL ; i++) {
        printf("    TOKEN %zu: %s\n", i, tokens[i]);
    }
    printf("[DEBUG] Tokens List END:\n");
}

// Print all commands for debugging
void print_all_commands(char ***commands) {
    if (commands == NULL || commands[0] == NULL) {
        printf("[DEBUG] Commands is NULL");
        return;
    }

    printf("[DEBUG] Commands List START:\n");
    for (size_t i = 0; commands[i] != NULL; i++) {
        printf("    COMMAND %zu: ", i);
        for (size_t j = 0; commands[i][j] != NULL; j++) {
            printf("%s ", commands[i][j]);  // Prints all tokens as one line
        }
        printf("\n");
    }
    printf("[DEBUG] Commands List END:\n");
}

// Helper function to match regex
int match_regex(const char *pattern, const char *string) {
    regex_t regex;
    int reti;

    // Compile regex pattern
    reti = regcomp(&regex, pattern, REG_EXTENDED);
    if (reti) {
        display_error("ERROR: Regcomp failed\n", "");
        return -1;
    }

    // Check for match
    reti = regexec(&regex, string, 0, NULL, 0);
    regfree(&regex); // Free regex memory

    if (reti == 0) {
        return 1; // Match
    }
    else {
        return 0; // No match
    }
}

// Helper to check if a piped input has valid format
// Return: 1 for valid, 0 for invalid
size_t is_valid_pipe_format(char *in_ptr) {
    if (match_regex("^\\s*\\|.*$", in_ptr)) {  // Input has leading pipe "|..."
        display_error("ERROR: Missing expression before pipe\n", "");
        return 0;
    }
    if (match_regex("^.*\\|\\s*\\|.*$", in_ptr)) {  // Input has consective pipes "..||.."
        display_error("ERROR: Missing expression after pipe\n", "");
        return 0;
    }
    if (match_regex("^.*\\|\\s*$", in_ptr)) {  // Input has trailing pipe "...|"
        display_error("ERROR: Missing expression after pipe\n", "");
        return 0;
    }
    return 1;
}

// Helper to check if a specific command line input has valid background format
// Return: 1 for valid, 0 for invalid
size_t is_valid_background_format(char *in_ptr) {
    char* str = strdup(in_ptr);
    int count = 0;
    char *curr = strtok(str, DELIMITERS);
    while (curr != NULL) {
        if (strcmp(curr, "&") == 0){
            count++;
        }
        curr = strtok(NULL, DELIMITERS);
    }
    free(str);

    if (count > 1) {  // Check if more than one stadalone &
        display_error("ERROR: Mysh only supports a single job per line\n", "");
        return 0;
    }
    if (match_regex("^.*\\s+&\\s*$", in_ptr)) {  // Last token is &
        return 1;
    }
    else if (match_regex("^\\s*&\\s*$", in_ptr)) {  // Input is just & alone
        return 1;
    }
    display_error("ERROR: Mysh only supports a single job per line\n", "");
    return 0;  // Invalid
}

// Helper to trim leading whitespace by modifying input string
void trim_leading_spaces(char *in_ptr) {
    if (in_ptr == NULL) {
        return;
    }
    char *start = in_ptr;
    while (*start != '\0'  && isspace(*start)) {
        start++;
    }
    memmove(in_ptr, start, strlen(start)+1);
}

// Helper to check if a piped command has exit
// Return: index of first command with exit, -1 if no exit found or failure
int has_exit(char *piped_input) {
    char *in_cpy = strdup(piped_input);
    char *cmd_line = strtok(in_cpy, "|");
    char *cmd_line_expanded;
    int index = -1;
    int i = 0;

    while (cmd_line != NULL) {
        cmd_line_expanded = expand_variables_in_command(cmd_line);
        if (match_regex("^\\s*exit\\s*$", cmd_line_expanded)) {  // exit alone
            index = i;
            free(cmd_line_expanded);
            break;
        }
        if (match_regex("^\\s*exit\\s*.*$", cmd_line_expanded)) {  // exit followed by other arguments
            index = i;
            free(cmd_line_expanded);
            break;
        }
		free(cmd_line_expanded);
        i++;
        cmd_line = strtok(NULL, "|");
    }

    free(in_cpy);
    return index;
}

// Helper to check if a command has & as a standalone token
// Return: 1 true, 0 false
size_t has_background(char *in_ptr) {
    char *pattern1= "^\\s*&\\s+.*$";  // First token is &
    char *pattern2= "^.*\\s+&\\s+.*$";  // One of the centre tokens is &
    char *pattern3= "^.*\\s+&\\s*$";  // Last token is &
    if (match_regex(pattern1, in_ptr) || match_regex(pattern2, in_ptr) || match_regex(pattern3, in_ptr)) {
        return 1;
    }
    return 0;
}

// Execute command
void execute_command(char **token_arr) {
    if (token_arr == NULL || token_arr[0] == NULL) {
        return;
    }

    size_t token_count = count_tokens(token_arr);

    char *token_arr_expanded[MAX_STR_LEN] = {NULL};  // Array with all tokens expanded
    for (size_t i = 0; i < token_count; i++) {
        token_arr_expanded[i] = expand_variables_in_command(token_arr[i]);
    }

    ssize_t builtin_fn_index = check_builtin(token_arr_expanded[0]);
    ssize_t variable_equals_index = check_variable(token_arr[0]);

    // Handle variable assignment
    if (variable_equals_index != -1) {
        if (token_count > 1) {
            char full_token[129]= "";
            size_t remaining_space = sizeof(full_token) - 1; // Leave space for null terminator
            for (size_t i = 0; i < token_count && remaining_space > 1; i++) {
                size_t token_len = strlen(token_arr[i]);
                if (token_len <= remaining_space) {
                    strncat(full_token, token_arr[i], remaining_space);
                    remaining_space -= strlen(token_arr[i]);
                }
                if(remaining_space > 1) {
                    strncat(full_token, " ", 2);
                    remaining_space -= 1;
                }
            }
            display_error("ERROR: Too many arguments in variable assignment: ", full_token);
            display_error("\n", "");
        }
        else {
            if (variable_equals_index == 0) {  // Bad form: "=<value>"
                display_error("ERROR: Invalid variable name: ", token_arr[0]);
                display_error("\n", "");
            }

            size_t name_len = variable_equals_index;
            char varName[name_len+1];  // Plus one for null
            strncpy(varName, token_arr[0], name_len);
            varName[name_len] = '\0';

            char *expanded_varName=expand_variables_in_command(varName);

            char *varValue = token_arr[0] + variable_equals_index + 1;

            char *expanded_varValue = expand_variables_in_command(varValue);

            int err=set_variable(expanded_varName, expanded_varValue);

            free(expanded_varName);
            free(expanded_varValue);

            if (err == -1){
                display_error("ERROR: Set variable failed: ", token_arr[0]);
                display_error("\n", "");
            }
        }
    }

    // Handle built-in command
    else if (builtin_fn_index != -1) {
        ssize_t err = BUILTINS_FN[builtin_fn_index](token_arr_expanded);
        if (err == -1) {
            display_error("ERROR: Builtin failed: ", token_arr_expanded[0]);
            display_error("\n", "");
        }
    }
    else {  // Non-implemented built-in
        int pid = fork();
        if (pid == -1) {
            display_error("ERROR: Fork failed: ", token_arr[0]);
            display_error("\n", "");
        }

        if (pid == 0) {  // Child
            execvp(token_arr_expanded[0], token_arr_expanded);  // Search and exec /bin or /usr/bin
            display_error("ERROR: Unknown command: ", token_arr_expanded[0]);
            display_error("\n", "");
            free_tokens(token_arr_expanded, token_count);
            exit(0);
        }
        else {
            waitpid(pid, NULL, 0);
        }
    }
    free_tokens(token_arr_expanded, token_count);  // Free all expanded tokens
}

// Execute command with BUILTIN_FN_PIPE
void execute_command_PIPE(char **token_arr) {
    if (token_arr == NULL || token_arr[0] == NULL) {
        return;
    }

    size_t token_count = count_tokens(token_arr);

    char *token_arr_expanded[MAX_STR_LEN] = {NULL};  // Array with all tokens expanded
    for (size_t i = 0; i < token_count; i++) {
        token_arr_expanded[i] = expand_variables_in_command(token_arr[i]);
    }

    ssize_t builtin_fn_index = check_builtin(token_arr_expanded[0]);
    ssize_t variable_equals_index = check_variable(token_arr[0]);

    // Handle variable assignment
    if (variable_equals_index != -1) {
        if (token_count > 1) {
            char full_token[129]= "";
            size_t remaining_space = sizeof(full_token) - 1; // Leave space for null terminator
            for (size_t i = 0; i < token_count && remaining_space > 1; i++) {
                size_t token_len = strlen(token_arr[i]);
                if (token_len <= remaining_space) {
                    strncat(full_token, token_arr[i], remaining_space);
                    remaining_space -= strlen(token_arr[i]);
                }
                if(remaining_space > 1) {
                    strncat(full_token, " ", 2);
                    remaining_space -= 1;
                }
            }
            display_error("ERROR: Too many arguments in variable assignment: ", full_token);
            display_error("\n", "");
        }
        else {
            if (variable_equals_index == 0) {  // Bad form: "=<value>"
                display_error("ERROR: Invalid variable name: ", token_arr[0]);
                display_error("\n", "");
            }

            size_t name_len = variable_equals_index;
            char varName[name_len+1];  // Plus one for null
            strncpy(varName, token_arr[0], name_len);
            varName[name_len] = '\0';

            char *expanded_varName=expand_variables_in_command(varName);

            char *varValue = token_arr[0] + variable_equals_index + 1;

            char *expanded_varValue = expand_variables_in_command(varValue);

            int err=set_variable(expanded_varName, expanded_varValue);

            free(expanded_varName);
            free(expanded_varValue);

            if (err == -1){
                display_error("ERROR: Set variable failed: ", token_arr[0]);
                display_error("\n", "");
            }
        }
    }

    // Handle built-in command
    else if (builtin_fn_index != -1) {
        ssize_t err = BUILTINS_FN_PIPE[builtin_fn_index](token_arr_expanded);
        if (err == -1) {
            display_error("ERROR: Builtin failed: ", token_arr_expanded[0]);
            display_error("\n", "");
        }
    }
    else {  // Non-implemented built-in
        int pid = fork();
        if (pid == -1) {
            display_error("ERROR: Fork failed: ", token_arr[0]);
            display_error("\n", "");
        }

        if (pid == 0) {  // Child
            execvp(token_arr_expanded[0], token_arr_expanded);  // Search and exec /bin or /usr/bin
            display_error("ERROR: Unknown command: ", token_arr_expanded[0]);
            display_error("\n", "");
            free_tokens(token_arr_expanded, token_count);
            exit(0);
        }
        else {
            waitpid(pid, NULL, 0);
        }
    }
    free_tokens(token_arr_expanded, token_count);  // Free all expanded tokens
}

// Execute a piped command
// Note: cmd is NULL-terminated array of tokens
void execute_pipe(int in_fd, int out_fd, char **cmd) {
    pid_t pid = fork();
    if (pid == -1) {
        display_error("ERROR: Fork failed\n", "");
        return;
    }

    if (pid == 0) {  // Child
		if (in_fd != STDIN_FILENO) {  // Redirect input
			dup2(in_fd, STDIN_FILENO);
			close(in_fd);
		}
		if (out_fd != STDOUT_FILENO) {  // Redirect output
			dup2(out_fd, STDOUT_FILENO);
			close(out_fd);
		}
		execute_command(cmd);
		exit(0);
    }

    // Parent (Close pipes after use)
    if (in_fd != STDIN_FILENO) {
        close(in_fd);
    }
    if (out_fd != STDOUT_FILENO) {
        close(out_fd);
    }
}

// Execute all commands in piped input
// Return: 0 on success, -1 on failure
ssize_t execute_piped_commands(char **commands, size_t cmd_count) {
    int in_fd = STDIN_FILENO;  // Initial input file
    int pids[cmd_count];  // Array to store pids for waiting
    int pipe_fds[2];

    for (size_t i = 0; i < cmd_count; i++) {
        char *cmd_tokens[MAX_STR_LEN] = {NULL};  // Array of tokens for one command
        tokenize_input(commands[i], cmd_tokens);

        if (strcmp(cmd_tokens[0], "exit") == 0) {  // Check for exit as first argument of command
            free_commands(commands, cmd_count);
			bn_exit(cmd_tokens);
        }

        if (i < cmd_count - 1) {  // Non-last command, output goes to STDIN
            if (pipe(pipe_fds) == -1) {  // Create a new pipe for all non-last commands
                display_error("ERROR: Pipe failed\n", "");
                free_commands(commands, cmd_count);
                return -1;
            }

            pids[i] = fork();
            if (pids[i] == -1) {
                display_error("ERROR: Fork failed\n", "");
                free_commands(commands, cmd_count);
                return -1;
            }

            if (pids[i] == 0) {  // Child
				close(pipe_fds[0]);  // Close reading
				execute_pipe(in_fd, pipe_fds[1], cmd_tokens);
				exit(0);
            }

            //Parent
            close(pipe_fds[1]);  // Close writing
            in_fd = pipe_fds[0];  // Next command reads from this new READING pipe
        }
        else {  // Last command, output goes to STDOUT
            pids[i] = fork();
            if (pids[i] == -1) {
                display_error("ERROR: Fork failed\n", "");
                free_commands(commands, cmd_count);
                return -1;
            }

            if (pids[i] == 0) {  // Child
                execute_pipe(in_fd, STDOUT_FILENO, cmd_tokens);
                exit(0);
            }
        }
    }

    // Parent
    for (size_t i = 0; i < cmd_count; i++) {  // Wait for all children to terminate
        waitpid(pids[i], NULL, 0);
    }

    free_commands(commands, cmd_count);
    return 0;
}

void sigint_handler(int sig) {
    (void)sig;
    display_message("\n");
    return;
}

// You can remove __attribute__((unused)) once argc and argv are used.
int main(__attribute__((unused)) int argc, 
         __attribute__((unused)) char* argv[]) {
    char *prompt = "mysh$ ";

    char input_buf[MAX_STR_LEN + 1];
    input_buf[MAX_STR_LEN] = '\0';
    char *token_arr[MAX_STR_LEN] = {NULL};
    char *cmd_arr[MAX_STR_LEN] = {NULL};

    // Ignore CTRL+C input
    struct sigaction sa;

    sa.sa_handler = sigint_handler;  // Set the handler function
    sigemptyset(&sa.sa_mask);        // Clear other blocked signals
    sa.sa_flags = 0;                 // No special flags

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction");
        exit(EXIT_FAILURE);
    }

    while (1) {
        // Display the prompt via the display_message function.
        display_message(prompt);
        fflush(stdin);

		int ret = get_input(input_buf);  // Non-suffix Ctrl+D input (exits)
        if (ret == 0) {
            free_variables();
            display_message("\n");
            break;
        }

        clean_bg_processes();

        // Tokenize input and execute
        int has_pipe = (strchr(input_buf, '|') != NULL);
        int ampersand = has_background(input_buf);
        int background = 0;  // By default not bg process

        if (ampersand) {
             background = is_valid_background_format(input_buf);
             if (background) {
                 int pid = fork();
                 if (pid == -1) {
                     display_error("ERROR: Fork failed\n", "");
                     continue;
                 }
                 if (pid != 0) {  // Parent
                     add_bg_process(pid, input_buf);
                     continue;  // Parent skips iteration, does not wait for child
                 }
                 else {  // Child - execute the new command with the & removed
                     int i = strlen(input_buf) - 1;
                     while (i >= 0) {
                         if (input_buf[i] == '&') {  // Valid format, & must be the last token, safe to remove last &
                             input_buf[i] = '\0';
                             break;
                         }
                         i--;
                     }
                 }
             }
             else {
                 continue;  // Break this iteration, invalid '&' use
             }
        }

        if (has_pipe) {  // Pipe(s)
            if (is_valid_pipe_format(input_buf)) {
                ssize_t exit_pos = has_exit(input_buf);
                size_t cmd_count = tokenize_piped_input(input_buf,cmd_arr);
                size_t cmd_final = 0;
                int pid = fork();
                if (pid == -1) {
                    display_error("ERROR: Fork failed\n", "");
                }

                if (pid == 0) {  // Child
				    for (size_t i = 0; i < cmd_count; i++) {
    					char *cmd = expand_variables_in_command(cmd_arr[i]);  // Dynamically allocated
	    				if (match_regex("^\\s*$", cmd)) {  // Check for empty commands
		    				if (i==0) {  // First command empty
			    				display_error("ERROR: Missing expression before pipe\n", "");
				    		}
					    	else{  // Non-first command empty
						    	display_error("ERROR: Missing expression after pipe\n", "");
    						}
	    					free(cmd);
		    				free_commands(cmd_arr, cmd_count);
			    		}
				    	free(cmd);
    				}

                    if (exit_pos >= 0) {
                        cmd_final = exit_pos+1;  // Executes commands up to exit command
                    }
                    else {
                        cmd_final = cmd_count;
                    }
                    execute_piped_commands(cmd_arr,cmd_final);
                    free_commands(cmd_arr, cmd_count);
                    exit(0);
                }

                // Parent
                waitpid(pid, NULL, 0);
                free_commands(cmd_arr, cmd_count);
                if (exit_pos >= 0) {
                    break;
                }
                if (background) {  // Only background process gets here
                    exit(0);
                }
            }
        }
        else {  // No pipes
            tokenize_input(input_buf, token_arr);
            execute_command(token_arr);
            if (background) {  // Only background process gets here
                exit(0);
            }
        }
        clean_bg_processes();
    }
    return 0;
}

