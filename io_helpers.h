#ifndef __IO_HELPERS_H__
#define __IO_HELPERS_H__

#include <sys/types.h>


#define MAX_STR_LEN 128
#define DELIMITERS " \t\n"     // Assumption: all input tokens are whitespace delimited


/* Prereq: pre_str, str are NULL terminated string
 */
void display_message(char *str);
void display_error(char *pre_str, char *str);


/* Prereq: in_ptr points to a character buffer of size > MAX_STR_LEN
 * Return: number of bytes read
 */
ssize_t get_input(char *in_ptr);


/* Prereq: in_ptr is a string, tokens is of size >= len(in_ptr)
 * Warning: in_ptr is modified
 * Return: number of tokens.
 */
size_t tokenize_input(char *in_ptr, char **tokens);

/* Prereq: in_ptr is a string, commands is of size > (number of pipe delimiters in in_ptr) + 1
 * Warning: in_ptr is modified
 * Return: number of commands.
 */
size_t tokenize_piped_input(char *in_ptr, char **commands);

// Free all tokens
void free_tokens(char **tokens, size_t num_tokens);

// Free all commands
void free_commands(char **commands, size_t num_commands);

// Count number of tokens
size_t count_tokens(char **tokens);

#endif