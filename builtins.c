#include <string.h>
#include <stdlib.h>

#include "builtins.h"
#include "io_helpers.h"
#include "variables.h"



// Helper for counting number of '$' in input
int count_dollars(const char *input) {
    int count = 0;
    int i = 0;
    while (input[i] != '\0') {
        if (input[i] == '$') {
            count++;
        }
        i++;
    }
    return count;
}


// ====== Command execution =====

/* Return: index of builtin or -1 if cmd doesn't match a builtin
 */
ssize_t check_builtin(const char *cmd) {
    for (int i = 0; i < BUILTINS_COUNT; i++) {
        if(strncmp(BUILTINS[i], cmd, MAX_STR_LEN)==0){
            return i;
        }
    }
    return -1;
}


// ===== Builtins =====

/* Prereq: tokens is a NULL terminated sequence of strings.
 * Return 0 on success and -1 on error ... but there are no errors on echo. 
 */
ssize_t bn_echo(char **tokens) {
    if (tokens[1] == NULL) {
        display_message("\n");
        return 0;
    }

    size_t remaining_space = MAX_STR_LEN - 5;  // Minus 5 to account for "echo " in command line
	char temp[MAX_STR_LEN];
    temp[0]='\0';
    size_t i = 1;

    // Create string with arguments seperated by a single space
    while (tokens[i] != NULL && remaining_space > 0) {
        size_t len = strlen(tokens[i]);
        if (len > remaining_space) {
            strncat(temp, tokens[i], remaining_space);
            remaining_space = 0;
        }
        else {
            strncat(temp, tokens[i], len);
            remaining_space -= len;
        }

        if (tokens[i + 1] != NULL && remaining_space > 1) {  // Add spaces between words except last
            strncat(temp, " ", remaining_space);
            remaining_space--;
        }
        i++;
    }

    size_t last_index = strlen(temp) - 1;
    if (strlen(temp) > 0) {
    	while (temp[last_index] == ' ') {
        	temp[last_index] = '\0';
        	last_index--;
    	}
	}

    display_message(temp);
    display_message("\n");
    return 0;
}

/* Prereq: tokens is a NULL terminated sequence of strings.
 * Return 0 on success and -1 on error ... but there are no errors on echo.
 */
ssize_t bn_echo_no_newline(char **tokens) {
    if (tokens[1] == NULL) {
        display_message("\n");
        return 0;
    }

    size_t remaining_space = MAX_STR_LEN - 5;  // Minus 5 to account for "echo " in command line
	char temp[MAX_STR_LEN];
    temp[0]='\0';
    size_t i = 1;

    // Create string with arguments seperated by a single space
    while (tokens[i] != NULL && remaining_space > 0) {
        size_t len = strlen(tokens[i]);
        if (len > remaining_space) {
            strncat(temp, tokens[i], remaining_space);
            remaining_space = 0;
        }
        else {
            strncat(temp, tokens[i], len);
            remaining_space -= len;
        }

        if (tokens[i + 1] != NULL && remaining_space > 1) {  // Add spaces between words except last
            strncat(temp, " ", remaining_space);
            remaining_space--;
        }
        i++;
    }

    size_t last_index = strlen(temp) - 1;
    if (strlen(temp) > 0) {
    	while (temp[last_index] == ' ') {
        	temp[last_index] = '\0';
        	last_index--;
    	}
	}

    display_message(temp);
    display_message("\n");
    return 0;
}

// Exit builtin
ssize_t bn_exit(char **tokens) {
    (void)tokens;
    free_variables();
    cmd_close_server(tokens);
    exit(0);
}