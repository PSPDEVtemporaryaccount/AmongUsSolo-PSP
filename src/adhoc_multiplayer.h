#ifndef AMONGUS_ADHOC_MULTIPLAYER_H
#define AMONGUS_ADHOC_MULTIPLAYER_H

#define ADHOC_MAX_REMOTE 4
#define ADHOC_MAX_ROOMS 12

typedef struct {
    char name[32];
    int x;
    int y;
    int color;
    int cosmetic;
    int active;
    int just_joined;
} AdhocRemotePlayer;

int adhoc_init(void);
int adhoc_host(void);
int adhoc_scan(void);
int adhoc_room_count(void);
const char *adhoc_room_name(int index);
int adhoc_join_room(int index);
int adhoc_is_connected(void);
int adhoc_is_host(void);
int adhoc_is_scanning(void);
int adhoc_status_code(void);
int adhoc_human_count(void);
const AdhocRemotePlayer *adhoc_remote_player(int index);
int adhoc_consume_join_event(void);
int adhoc_consume_start_event(void);
void adhoc_update(int x, int y, int color, int cosmetic);
void adhoc_start_game(int bot_count);
int adhoc_start_bot_count(void);
void adhoc_leave(void);

#endif
