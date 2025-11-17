#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>
#include <regex.h>

#include "io_helpers.h"
#include "variables.h"

// Helper function to match regex
int _match_regex(const char *pattern, const char *string) {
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

// Function to free tokens
void free_tokens(char **tokens, size_t token_count) {
    for (size_t i = 0; i < token_count; i++) {
        if (tokens[i] != NULL) {
            free(tokens[i]);
            tokens[i] = NULL;
        }
        else{
            break;
        }
    }
}

// Function to free commands
void free_commands(char **commands, size_t cmd_count) {
    if (commands == NULL) {
        return;  // Avoid null pointer access
    }
    for (size_t i = 0; i < cmd_count; i++) {
        if (commands[i] != NULL) {
            free(commands[i]);
            commands[i] = NULL;
        }
        else{
            break;
        }
    }
}

// Function to count tokens
size_t count_tokens(char **tokens){
    size_t num_tokens = 0;
    while(tokens[num_tokens] != NULL){
        num_tokens++;
    }
    return num_tokens;
}


// ===== Output helpers =====

/* Prereq: str is a NULL terminated string
 */
void display_message(char *str) {
    write(STDOUT_FILENO, str, strnlen(str, MAX_STR_LEN));
}


/* Prereq: pre_str, str are NULL terminated string
 */
void display_error(char *pre_str, char *str) {
    write(STDERR_FILENO, pre_str, strnlen(pre_str, MAX_STR_LEN));
    write(STDERR_FILENO, str, strnlen(str, MAX_STR_LEN));
}


// ===== Input tokenizing =====

/* Prereq: in_ptr points to a character buffer of size > MAX_STR_LEN
 * Return: number of bytes read
 */
ssize_t get_input(char *in_ptr) {
    int retval = read(STDIN_FILENO, in_ptr, MAX_STR_LEN+1); // Not a sanitizer issue since in_ptr is allocated as MAX_STR_LEN+1
    int read_len = retval;
    if (retval == -1) {
        read_len = 0;
    }
    if (read_len > MAX_STR_LEN) {
        read_len = 0;
        retval = -1;
        write(STDERR_FILENO, "ERROR: input line too long\n", strlen("ERROR: input line too long\n"));
        int junk = 0;
        while((junk = getchar()) != EOF && junk != '\n');
    }
    in_ptr[read_len] = '\0';
    return retval;
}

/* Prereq: in_ptr is a string, tokens is of size >= len(in_ptr)
 * Warning: in_ptr is modified
 * Return: number of tokens.
 */
size_t tokenize_input(char *in_ptr, char **tokens) {
    size_t token_count = 0;
    char *curr_ptr = strtok(in_ptr, DELIMITERS);

    while (curr_ptr != NULL) {
        tokens[token_count] = curr_ptr;
        token_count++;
        curr_ptr = strtok(NULL, DELIMITERS);
    }

    tokens[token_count] = NULL;
    return token_count;
}

/* Prereq: in_ptr is a string, commands is of size > (number of pipe delimiters in in_ptr) + 1
 * Warning: in_ptr is modified
 * Return: number of commands or -1 if failure
 */
size_t tokenize_piped_input(char *in_ptr, char **commands_arr) {
    size_t cmd_count = 0;
    char *cmd_line = strtok(in_ptr, "|");

    while (cmd_line != NULL) {
        commands_arr[cmd_count] = strdup(cmd_line);  // Allocate memory for each command string
        if (commands_arr[cmd_count] == NULL) {
            display_error("ERROR: Memory allocation failed", cmd_line);
            display_error("\n","");
            free_commands(commands_arr, cmd_count);
            return -1;
        }

        cmd_count++;
        cmd_line = strtok(NULL, "|");
    }

    commands_arr[cmd_count] = NULL; // NULL-terminate the command list
    return cmd_count;
}