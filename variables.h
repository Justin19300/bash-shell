#ifndef __VARIABLES_H__
#define __VARIABLES_H__

#include <stddef.h>

/* Type for variable environment.
 * Return: 0 on success and -1 on error
 */
ssize_t set_variable(char *name, char *value);

/* Return: index of the equal sign position and -1 if no equal sign
 */
ssize_t check_variable(char *input);

/* Return: the stored string of a variable and NULL if variable is undefined.
 */
char *get_variable(char *name);

/* Free all allocated variables
 */
void free_variables();

/* Prints all variables
 */
void print_all_variables();

/* Expands variables in an entire command line before execution.
 * - Expands every `$variable`
 * - Stops expansion at whitespace, end of string, or another `$`
 * - Truncates the final expanded command line to 128 characters
 * Return: new dynamically allocated string with all variables expanded truncated to 128
 */
char *expand_variables_in_command(char *input);


#endif
