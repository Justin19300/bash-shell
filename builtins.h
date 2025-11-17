#ifndef __BUILTINS_H__
#define __BUILTINS_H__

#include <unistd.h>
#include "commands.h"


/* Type for builtin handling functions
 * Input: Array of tokens
 * Return: >=0 on success and -1 on error
 */
typedef ssize_t (*bn_ptr)(char **);
ssize_t bn_echo(char **tokens);

ssize_t bn_echo_no_newline(char **tokens);

ssize_t bn_exit(char **tokens);


/* Return: index of builtin or -1 if cmd doesn't match a builtin
 */
ssize_t check_builtin(const char *cmd);


/* BUILTINS and BUILTINS_FN are parallel arrays of length BUILTINS_COUNT
 */
static const char * const BUILTINS[] = {"echo","ls","cd","cat","wc","exit","ps","kill","start-server","close-server","send","start-client"};
static const bn_ptr BUILTINS_FN[] = {bn_echo,cmd_ls, cmd_cd, cmd_cat, cmd_wc, bn_exit, cmd_ps, cmd_kill, cmd_start_server, cmd_close_server, cmd_send, cmd_start_client, NULL};    // Extra null element for 'non-builtin'
static const bn_ptr BUILTINS_FN_PIPE[] = {bn_echo_no_newline,cmd_ls, cmd_cd, cmd_cat, cmd_wc, bn_exit, cmd_ps, cmd_kill, cmd_start_server, cmd_close_server, cmd_send, cmd_start_client, NULL};    // Extra null element for 'non-builtin'
static const ssize_t BUILTINS_COUNT = sizeof(BUILTINS) / sizeof(char *);

#endif