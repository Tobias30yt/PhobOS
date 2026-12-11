#ifndef PH_FFMPEG_PORT_H
#define PH_FFMPEG_PORT_H

int ffmpeg_play_wav(const char *path);
int phobos_play_mp3(const char *path);
void command_media(char *args);
void command_ffmpeg(char *args);
void command_ffplay(char *args);

#endif
/* The values look interchangeable. They have hired a lawyer to disagree. */
