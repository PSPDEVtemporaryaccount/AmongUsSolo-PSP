#ifndef AMONGUS_AI_H
#define AMONGUS_AI_H
#define AI_BOT_COUNT 14
#define AI_ENTITY_COUNT (AI_BOT_COUNT + 1)
#define AI_ROOM_COUNT 12
#define AI_TASKS_PER_CREWMATE 3
#define AI_MAX_CHAT_MESSAGES 48
#define AI_TASK_TYPE_COUNT 8
#define AI_LEARNING_MAGIC 0x41495531u
#define AI_LEARNING_VERSION 2u
typedef enum { AI_CREWMATE=0, AI_IMPOSTOR=1 } AiRole;
typedef enum { AI_PLAYING=0, AI_DISCUSSION=1, AI_VOTING=2, AI_CREW_WIN=3, AI_IMPOSTOR_WIN=4 } AiPhase;
typedef struct { int tick,speaker,kind; char text[112]; } AiMessage;
typedef struct { unsigned int magic,version; unsigned char skill[AI_BOT_COUNT][AI_TASK_TYPE_COUNT]; unsigned int attempts[AI_BOT_COUNT][AI_TASK_TYPE_COUNT],successes[AI_BOT_COUNT][AI_TASK_TYPE_COUNT]; } AiLearning;
typedef struct {
 const char *name; AiRole role; int alive,room,target_room,tasks_done,task_type,task_attempt_cooldown;
 unsigned char skill[AI_TASK_TYPE_COUNT]; unsigned int task_attempts[AI_TASK_TYPE_COUNT],task_successes[AI_TASK_TYPE_COUNT];
 int last_seen_impostor_room,last_seen_impostor_tick;
 int last_seen_room[AI_ENTITY_COUNT],last_seen_tick[AI_ENTITY_COUNT],suspicion[AI_ENTITY_COUNT],evidence[AI_ENTITY_COUNT];
 int personality,confidence; unsigned int rng;
} AiBot;
typedef struct {
 AiBot bots[AI_BOT_COUNT]; int bot_count,human_alive,human_room; AiRole human_role;
 AiLearning learning; int learning_dirty; AiPhase phase; int tick,impostor_index,total_tasks,completed_tasks,bodies,body_room,body_victim,reporter,meeting_timer;
 int votes[AI_ENTITY_COUNT],ejected,winner,impostor_cooldown,emergency_meeting_used,chat_count,public_target,public_speaker,public_claim_tick;
 AiMessage chat[AI_MAX_CHAT_MESSAGES]; char last_player_message[112]; int player_message_count,player_message_replies; char event[128];
} AiGame;
void ai_learning_init(AiLearning*);
void ai_init(AiGame*,const AiLearning*);
void ai_init_count(AiGame*,const AiLearning*,int);
void ai_set_human_state(AiGame*,int,int);
void ai_force_meeting(AiGame*);
void ai_report_body(AiGame*,int);
void ai_human_kill_bot(AiGame*,int);
void ai_player_vote(AiGame*,int);
void ai_player_message(AiGame*,const char*);
void ai_step(AiGame*);
const char *ai_room_name(int);
const char *ai_phase_name(AiPhase);
#endif
