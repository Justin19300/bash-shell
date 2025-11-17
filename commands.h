#ifndef __COMMANDS_H__
#define __COMMANDS_H__

#include <unistd.h>

/* Lists files and directories
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_ls(char **tokens);

/* Changes directory
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_cd(char **tokens);

/* Displays file contents
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_cat(char **tokens);

/* Counts words, characters, and lines in a file
 * Return: 0 on success, -1 on failure
 */
ssize_t cmd_wc(char **tokens);

// Adds a background process
// Return: 0 on success, -1 on failure
ssize_t add_bg_process(int pid, char *command);

// List process names and ids for all processes launched by this shell
// Return: 0 on success, -1 on failure
ssize_t cmd_ps(char **tokens);

// Function to check for complete background processes and print a message
// Return: 0 on success, -1 on failure
ssize_t clean_bg_processes();

// Send signal number signum to the process with id pid
// Return: 0 on success, -1 on failure
ssize_t cmd_kill(char **tokens);

// Start a non-blocking server
// Return: 0 on success, -1 on failure
ssize_t cmd_start_server(char **tokens);

// Close the currently running server
// Return: 0 on success, -1 on failure
ssize_t cmd_close_server(char **tokens);

// Send a message to a server
// Return: 0 on success, -1 on failure
ssize_t cmd_send(char **tokens);

// Start a client to connect and send messages interactively
// Return: 0 on success, -1 on failure
ssize_t cmd_start_client(char **tokens);

#endif