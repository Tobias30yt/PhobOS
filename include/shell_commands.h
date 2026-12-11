#ifndef SHELL_COMMANDS_H
#define SHELL_COMMANDS_H

void command_proctest(char *args);
void command_ring3test(char *args);
void command_vmmtest(char *args);
void command_runelf(char *args);
void command_mkdir(char *args);
void command_write(char *args);
void command_fputest(char *args);
void command_runtimetest(char *args);
void command_help(char *args);
void command_clear(char *args);
void command_version(char *args);
void command_echo(char *args);
void command_mem(char *args);
void command_sysinfo(char *args);
void command_ls(char *args);
void command_cat(char *args);
void command_history(char *args);
void command_cacheinfo(char *args);
void command_uptime(char *args);
void command_mouseinfo(char *args);
void command_desktop(char *args);
void command_calculator(char *args);
void command_monitor(char *args);
void command_clock(char *args);
void command_date(char *args);
void command_clocktest(char *args);
void command_screenshot(char *args);
void command_screenshottest(char *args);
void command_reboot(char *args);
void command_halt(char *args);
void command_ffmpeg(char *args);
void command_ffplay(char *args);
void command_media(char *args);

void shell_print_history(void);

#endif
