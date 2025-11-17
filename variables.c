#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "variables.h"
#include "io_helpers.h"

#define MAX_EXPANSION_LENGTH 128

typedef struct {
    char *name;
    char *value;
    } Variable;

static Variable *VariableEnv = NULL;  // Array to store variables.
static int var_count = 0;  // Number of variables.

// ====== Variable setting =====

/* Return: 0 on success and -1 on error
 */
ssize_t set_variable(char *name, char *value){
    // Check if the variable already exists
    for(int i = 0; i < var_count; i++){
        if(strcmp(name, VariableEnv[i].name) == 0){
            char *new_value = malloc(sizeof(char) * (strlen(value) + 1));
            if(new_value == NULL){
                display_error("ERROR: Failed to allocate memory for existing variable value: ", value);
                display_error("\n","");
                return -1;
            }
            strncpy(new_value, value, strlen(value));
            new_value[strlen(value)] = '\0';
            free(VariableEnv[i].value);
            VariableEnv[i].value = new_value;
            return 0;
        }
    }

    // Expanding VariableEnv array
    Variable *temp = realloc(VariableEnv, sizeof(Variable) * (var_count + 1));
    if (temp == NULL){
        display_error("ERROR: Failed to allocate memory for new variable in array: ", name);
        display_error("\n","");
        return -1;
    }

    VariableEnv = temp;

    // Allocate memory for name and value
    VariableEnv[var_count].name = malloc(sizeof(char) * (strlen(name) + 1));
    VariableEnv[var_count].value = malloc(sizeof(char) * (strlen(value) + 1));

    if (VariableEnv[var_count].name == NULL) {
        display_error("ERROR: Failed to allocate memory for new variable name: ", name);
        display_error("\n","");
        free(VariableEnv[var_count].name);
        return -1;
    }

    if (VariableEnv[var_count].value == NULL) {
    	display_error("ERROR: Failed to allocate memory for new variable value: ", value);
        display_error("\n","");
        free(VariableEnv[var_count].value);
        return -1;
    }

    // Setting variable name and value
    strncpy(VariableEnv[var_count].name, name, strlen(name));
    VariableEnv[var_count].name[strlen(name)] = '\0';
    strncpy(VariableEnv[var_count].value, value, strlen(value));
    VariableEnv[var_count].value[strlen(value)] = '\0';

    var_count++;
    return 0;
}

/* Return: index of the first equal sign position and -1 if no equal sign
 */
ssize_t check_variable(char *input){
    char *equals_pos = strchr(input, '=');
    if (equals_pos == NULL){
        return -1;
    }
    ssize_t index = equals_pos - input;
    return index;
}

/* Return: the stored string of a variable and NULL if variable is undefined.
 */
char *get_variable(char *name){
    for(int i = 0; i < var_count; i++){
        if(strcmp(name, VariableEnv[i].name) == 0){
            return VariableEnv[i].value;
        }
    }
    return NULL;
}

/* Free all allocated variables
 */
void free_variables(){
    for(int i = 0; i < var_count; i++){
        free(VariableEnv[i].name);
        free(VariableEnv[i].value);
    }
    free(VariableEnv);
    VariableEnv = NULL;  // Removes danling pointer
    var_count = 0;
}

// Print all variables for debugging
void print_all_variables(){
    for(int i = 0; i < var_count; i++){
        printf("VARIABLE %d\n\tName: %s\n\tValue: %s\n", i,VariableEnv[i].name, VariableEnv[i].value);
    }
}


/* Expands variables in an entire command line before execution.
 * - Expands every `$variable`
 * - Stops expansion at whitespace, end of string, or another `$`
 * - Truncates the final expanded command line to 128 characters
 * Return: new dynamically allocated string with all variables expanded truncated to 128
 */
char *expand_variables_in_command(char *input) {
    if (!strchr(input, '$')) {
        return strdup(input); // No variable expansion, return copy
    }

    char *temp = malloc(MAX_STR_LEN + 1);
    if (!temp) {
        display_error("ERROR: Memory allocation failed in expand_variables_in_command\n", "");
        return NULL;
    }
    temp[0] = '\0';

    size_t len = strlen(input);
    size_t remaining_space = MAX_STR_LEN;
    size_t i = 0;

    while (i < len && remaining_space > 0) {
        if (input[i] == '$') {
            // Check if a variable follows
            if (i + 1 < len && input[i + 1] != ' ' && input[i + 1] != '\t' &&
                input[i + 1] != '\n' && input[i + 1] != '$' && input[i + 1] != '\0') {

                // Extract variable name
                char var_name[128] = "";
                size_t var_name_len = 0;
                i++;  // Skip `$`

                while (i < len && input[i] != ' ' && input[i] != '\t' &&
                       input[i] != '\n' && input[i] != '$' && input[i] != '\0') {
                    if (var_name_len < sizeof(var_name) - 1) {
                        var_name[var_name_len] = input[i];
                        var_name_len++;
                    }
                    i++;
                }
                var_name[var_name_len] = '\0';
                if (input[i] == '$') {  // Correction for next expansion
                    i--;
                }

                // Retrieve variable value
                char *var_value = get_variable(var_name);
                if (var_value != NULL) {
                    size_t val_len = strlen(var_value);
                    if (val_len < remaining_space) {
                        strncat(temp, var_value, val_len);
                        remaining_space -= val_len;
                    }
                    else {
                        strncat(temp, var_value, remaining_space);
                        remaining_space = 0;
                    }
                }
            }
            else {
                // Treat `$` as a normal character
                if (remaining_space > 0) {
                    strncat(temp, "$", remaining_space);
                    remaining_space--;
                }
            }
        }
        else {
            // Append normal characters
            if (remaining_space > 0) {
                strncat(temp, &input[i], 1);
                remaining_space--;
            }
        }
        i++;
    }
    temp[MAX_STR_LEN] = '\0';
    return temp;
}