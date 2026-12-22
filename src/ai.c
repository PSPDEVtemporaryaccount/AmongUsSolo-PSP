#include "ai.h"
#include <stdio.h>
#include <string.h>
#ifdef __PSP__
#include <pspkernel.h>
#endif

static const char *names[AI_BOT_COUNT] = {
    "Nova", "Moka", "Pixel", "Nox", "Sushi", "Orbit", "Bulle", "Zephyr",
    "Comet", "Kiwi", "Tango", "Litchi", "Cosmos", "Pesto"
};
static const char *rooms[AI_ROOM_COUNT] = {
    "Cafeteria", "Weapons", "O2", "Navigation", "Shields", "Comms",
    "Storage", "Admin", "Electrical", "Lower Engine", "Upper Engine", "MedBay",
    "Reactor", "Security"
};
static const unsigned short links[AI_ROOM_COUNT] = {
    (1<<1)|(1<<6)|(1<<7)|(1<<10)|(1<<11), /* Cafeteria */
    (1<<0)|(1<<2),                       /* Weapons */
    (1<<1)|(1<<3)|(1<<7),                /* O2 */
    (1<<2)|(1<<4),                       /* Navigation */
    (1<<3)|(1<<5)|(1<<6),                /* Shields */
    (1<<4)|(1<<6)|(1<<7),                /* Comms */
    (1<<0)|(1<<4)|(1<<5)|(1<<7)|(1<<8)|(1<<9), /* Storage */
    (1<<0)|(1<<2)|(1<<5)|(1<<6)|(1<<8)|(1<<11), /* Admin */
    (1<<6)|(1<<7)|(1<<9)|(1<<10)|(1<<13), /* Electrical */
    (1<<6)|(1<<8)|(1<<10)|(1<<12),        /* Lower Engine */
    (1<<0)|(1<<8)|(1<<9)|(1<<11)|(1<<12)|(1<<13), /* Upper Engine */
    (1<<0)|(1<<7)|(1<<10)|(1<<13),        /* MedBay */
    (1<<9)|(1<<10)|(1<<13),               /* Reactor */
    (1<<8)|(1<<10)|(1<<11)|(1<<12)        /* Security */
};
static const int task_rooms[] = {1,2,3,4,5,7,8,11};
static const char *task_names[] = {
    "Télécharger les données", "Nettoyer le filtre O2", "Tracer la trajectoire",
    "Calibrer les boucliers", "Rétablir les communications", "Passer la carte",
    "Réparer le câblage", "Inspecter les échantillons"
};

/* Initial abilities are individual and task-specific. Moka starts highly
   skilled at the Admin card swipe; Nox starts as a complete beginner there. */
static const unsigned char initial_skill[AI_BOT_COUNT][AI_TASK_TYPE_COUNT] = {
    {55, 48, 62, 50, 58, 52, 45, 60}, /* Nova */
    {82, 78, 88, 76, 84,100, 80, 90}, /* Moka */
    {68, 72, 74, 66, 70, 65, 78, 72}, /* Pixel */
    {25, 30, 22, 28, 24,  0, 20, 26}, /* Nox */
    {72, 62, 68, 74, 70, 76, 64, 82}, /* Sushi */
    {48, 58, 52, 64, 60, 42, 68, 55}, /* Orbit */
    {60, 66, 58, 72, 62, 58, 74, 64}, /* Bulle */
    {64, 54, 70, 60, 66, 68, 56, 72}, /* Zephyr */
    {58, 64, 52, 70, 61, 55, 67, 63}, /* Comet */
    {76, 58, 69, 63, 72, 74, 60, 68}, /* Kiwi */
    {43, 71, 57, 65, 54, 62, 73, 49}, /* Tango */
    {67, 75, 61, 78, 69, 57, 64, 80}, /* Litchi */
    {52, 60, 76, 58, 73, 66, 55, 71}, /* Cosmos */
    {71, 53, 65, 72, 59, 81, 70, 62}  /* Pesto */
};

void ai_learning_init(AiLearning *learning) {
    int i, t;
    memset(learning, 0, sizeof(*learning));
    learning->magic = AI_LEARNING_MAGIC;
    learning->version = AI_LEARNING_VERSION;
    for (i = 0; i < AI_BOT_COUNT; ++i)
        for (t = 0; t < AI_TASK_TYPE_COUNT; ++t)
            learning->skill[i][t] = initial_skill[i][t];
}

static int task_type_for_room(int room) {
    int t;
    for (t = 0; t < AI_TASK_TYPE_COUNT; ++t)
        if (task_rooms[t] == room) return t;
    return 0;
}

/* Personality profiles alter vocabulary, confidence and conversational style.
   Sentences are assembled from current memories and meeting context, not selected
   as complete canned dialogue lines. */
typedef struct {
    const char *opening[5];
    const char *uncertain[5];
    const char *agree[5];
    int confidence;
} AiVoice;

static const AiVoice voices[5] = {
    {{"Euh,", "De mon côté,", "Si je peux ajouter quelque chose,", "Attendez,", "J'ai surtout remarqué que"},
     {"je préfère rester prudent", "je n'ai pas assez d'éléments", "je peux me tromper", "je ne suis pas certain", "il me manque une partie de l'histoire"},
     {"ça mérite qu'on vérifie", "je suis assez d'accord", "gardons ça en tête", "ce détail compte aussi", "on devrait recouper ça"}, 38},
    {{"Franchement,", "Bon,", "Écoutez,", "Je vais être direct,", "Honnêtement,"},
     {"ça me paraît suspect", "je ne suis pas convaincu", "il faut éclaircir ça", "cette version me semble fragile", "je trouve ça assez étrange"},
     {"ça se tient", "je confirme ce point", "il faut creuser cette piste", "ça renforce mon doute", "je suis prêt à suivre cette piste"}, 72},
    {{"Attendez,", "Alors,", "Pour ma part,", "J'ajoute un détail,", "De ce que j'ai vu,"},
     {"je n'ai pas tout suivi", "je voudrais entendre les autres", "il manque peut-être un détail", "je ne veux pas tirer de conclusion", "je ne suis pas sûr d'avoir compris"},
     {"je vois ce que tu veux dire", "c'est possible", "on devrait comparer nos versions", "ça mérite une vérification", "je retiens cette information"}, 48},
    {{"En regardant les faits,", "Logiquement,", "Si on remet les événements dans l'ordre,", "D'après mes observations,", "En recoupant les déplacements,"},
     {"les informations sont incomplètes", "ce détail ne suffit pas", "il faut recouper les horaires", "la chronologie reste floue", "il manque une preuve concrète"},
     {"cette piste est cohérente", "ce témoignage est utile", "la chronologie compte", "les déplacements vont dans ce sens", "c'est un élément vérifiable"}, 66},
    {{"Mouais,", "Je demande à voir,", "Je reste méfiant :", "Je ne suis pas convaincu,", "Il y a quand même un problème :"},
     {"ce récit ne me convainc pas", "il y a une incohérence", "je veux une autre explication", "je garde des réserves", "je préfère attendre une preuve"},
     {"ça demande confirmation", "je garde un doute", "ne concluons pas trop vite", "je veux comparer les témoignages", "ça peut aussi être une coïncidence"}, 58}
};

const char *ai_room_name(int room) {
    return (room < 0 || room >= AI_ROOM_COUNT) ? "Unknown" : rooms[room];
}
const char *ai_phase_name(AiPhase phase) {
    switch (phase) {
        case AI_PLAYING: return "PLAYING";
        case AI_DISCUSSION: return "DISCUSSION";
        case AI_VOTING: return "VOTING";
        case AI_CREW_WIN: return "CREW WINS";
        case AI_IMPOSTOR_WIN: return "IMPOSTOR WINS";
        default: return "UNKNOWN";
    }
}
static unsigned int random_next(AiBot *b) {
    b->rng = b->rng * 1664525u + 1013904223u;
    return b->rng;
}
static int random_range(AiBot *b, int max) {
    return max > 0 ? (int)(random_next(b) % (unsigned int)max) : 0;
}
static void set_event(AiGame *g, const char *s) {
    snprintf(g->event, sizeof(g->event), "%s", s);
}
static void add_chat(AiGame *g, int speaker, int kind, const char *message) {
    AiMessage *m;
    if (g->chat_count >= AI_MAX_CHAT_MESSAGES) return;
    m = &g->chat[g->chat_count++];
    m->tick = g->tick;
    m->speaker = speaker;
    m->kind = kind;
    snprintf(m->text, sizeof(m->text), "%s", message);
}

void ai_player_message(AiGame *g, const char *message) {
    if (!g || !message || !message[0] || !g->human_alive || g->phase != AI_DISCUSSION) return;
    snprintf(g->last_player_message, sizeof(g->last_player_message), "%s", message);
    ++g->player_message_count;
    add_chat(g, g->bot_count, 0, message);
}
static int entity_alive(const AiGame *g,int index){if(index==g->bot_count)return g->human_alive;return index>=0&&index<g->bot_count&&g->bots[index].alive;}
static const char *entity_name(const AiGame *g,int index){if(index==g->bot_count)return "Joueur";return(index>=0&&index<g->bot_count)?g->bots[index].name:"Inconnu";}
static int alive_count(const AiGame *g,AiRole role){int i,n=0;for(i=0;i<g->bot_count;i++)if(g->bots[i].alive&&g->bots[i].role==role)++n;if(g->human_alive&&g->human_role==role)++n;return n;}
static int next_room(int from, int to) {
    int queue[AI_ROOM_COUNT], prev[AI_ROOM_COUNT], head=0, tail=0, i;
    for(i=0;i<AI_ROOM_COUNT;i++) prev[i]=-1;
    queue[tail++]=from; prev[from]=from;
    while(head<tail) {
        int r=queue[head++];
        if(r==to) break;
        for(i=0;i<AI_ROOM_COUNT;i++)
            if((links[r]&(1u<<i)) && prev[i]<0) {
                prev[i]=r; queue[tail++]=i;
            }
    }
    if(prev[to]<0 || to==from) return from;
    i=to;
    while(prev[i]!=from && i!=from) i=prev[i];
    return i;
}
static void choose_task(AiBot *b) {
    b->task_type = random_range(b, AI_TASK_TYPE_COUNT);
    b->target_room = task_rooms[b->task_type];
    if (b->target_room == b->room) {
        b->task_type = (b->task_type + 1 + random_range(b, AI_TASK_TYPE_COUNT - 1))
                       % AI_TASK_TYPE_COUNT;
        b->target_room = task_rooms[b->task_type];
    }
    b->task_attempt_cooldown = 0;
}

/* One discrete attempt, not a timed progress bar. Failure teaches this bot
   only; success probability comes from its own skill for this exact task. */
static void attempt_task(AiGame *g, AiBot *b, int bot_index) {
    int type = b->task_type;
    int skill;
    if (type < 0 || type >= AI_TASK_TYPE_COUNT ||
        b->tasks_done >= AI_TASKS_PER_CREWMATE) return;

    skill = b->skill[type];
    ++b->task_attempts[type];
    if (random_range(b, 100) < skill) {
        ++b->task_successes[type];
        if (b->skill[type] < 100) ++b->skill[type];
        ++b->tasks_done;
        ++g->completed_tasks;
        g->learning.skill[bot_index][type] = b->skill[type];
        g->learning.attempts[bot_index][type] = b->task_attempts[type];
        g->learning.successes[bot_index][type] = b->task_successes[type];
        g->learning_dirty = 1;
        snprintf(g->event, sizeof(g->event), "%s réussit %s (compétence %u/100, essai %u).",
                 b->name, task_names[type], (unsigned int)b->skill[type],
                 b->task_attempts[type]);
        if (b->tasks_done < AI_TASKS_PER_CREWMATE) choose_task(b);
        else {
            b->task_type = -1;
            b->target_room = b->room;
            b->task_attempt_cooldown = 0;
        }
    } else {
        /* Repeated practice gradually raises the chance of success. */
        if (b->skill[type] <= 96) b->skill[type] += 4;
        else b->skill[type] = 100;
        g->learning.skill[bot_index][type] = b->skill[type];
        g->learning.attempts[bot_index][type] = b->task_attempts[type];
        g->learning.successes[bot_index][type] = b->task_successes[type];
        g->learning_dirty = 1;
        snprintf(g->event, sizeof(g->event), "%s rate %s (compétence %u/100, essai %u).",
                 b->name, task_names[type], (unsigned int)b->skill[type],
                 b->task_attempts[type]);
    }
}

static void move_bots(AiGame *g) {
    int i;
    for (i = 0; i < g->bot_count; ++i) {
        AiBot *b = &g->bots[i];
        if (!b->alive) continue;
        if (b->room != b->target_room && g->tick % 4 == (i % 4)) {
            b->room = next_room(b->room, b->target_room);
        } else if (b->room == b->target_room && b->role == AI_CREWMATE &&
                   b->task_type >= 0 && b->tasks_done < AI_TASKS_PER_CREWMATE) {
            if (b->task_attempt_cooldown > 0) {
                --b->task_attempt_cooldown;
            } else {
                b->task_attempt_cooldown = 5 + random_range(b, 6);
                attempt_task(g, b, i);
            }
        }
    }
}

/* Every agent records only encounters it could physically observe. */
static void observe_encounters(AiGame *g) {
    int i,j;
    if(g->tick%4!=0) return;
    for(i=0;i<g->bot_count;i++) {
        AiBot *observer=&g->bots[i];
        if(!observer->alive) continue;
        for(j=0;j<g->bot_count;j++) {
            AiBot *seen=&g->bots[j];
            if(i==j || !seen->alive || observer->room!=seen->room) continue;
            observer->last_seen_room[j]=seen->room;
            observer->last_seen_tick[j]=g->tick;
        }
        if(g->human_alive&&observer->room==g->human_room){observer->last_seen_room[g->bot_count]=g->human_room;observer->last_seen_tick[g->bot_count]=g->tick;}
    }
}

/* A public accusation is hearsay. Each listener updates their own belief,
   weighted by their personality; no hidden role information is distributed. */
static void publish_claim(AiGame *g, int speaker, int target, int strength) {
    int i;
    if(target<0 || target>g->bot_count || target==speaker) return;
    g->public_target=target;
    g->public_speaker=speaker;
    g->public_claim_tick=g->tick;
    for(i=0;i<g->bot_count;i++) {
        AiBot *listener=&g->bots[i];
        int delta;
        if(i==speaker || !listener->alive) continue;
        delta=(strength*(voices[listener->personality].confidence+30))/100;
        if(delta<2) delta=2;
        listener->suspicion[target]+=delta;
        if(listener->suspicion[target]>90) listener->suspicion[target]=90;
    }
}

static void begin_meeting(AiGame *g, int reporter, int body) {
    char line[112];
    g->phase=AI_DISCUSSION;
    g->meeting_timer=0;
    g->reporter=reporter;
    g->body_victim=body;
    g->public_target=-1;
    g->public_speaker=-1;
    if(body>=0){const char *victim=entity_name(g,body);g->body_room=(body<g->bot_count)?g->bots[body].room:g->human_room;snprintf(g->event,sizeof(g->event),"%s signale le corps de %s dans %s.",entity_name(g,reporter),victim,ai_room_name(g->body_room));snprintf(line,sizeof(line),"J'ai trouvé %s dans %s.",victim,ai_room_name(g->body_room));}
    else{g->body_room=-1;snprintf(g->event,sizeof(g->event),"%s convoque une réunion d'urgence.",entity_name(g,reporter));snprintf(line,sizeof(line),"J'aimerais qu'on fasse le point sur ce qu'on a observé.");}
    add_chat(g,reporter,0,line);
}

static void impostor_action(AiGame *g) {
    int i, j, target=-1;
    AiBot *im;
    if(g->impostor_index>=g->bot_count || g->impostor_cooldown>0) return;
    im=&g->bots[g->impostor_index];
    if(!im->alive) return;
    for(i=0;i<g->bot_count;i++) {
        int witnesses=0;
        if(i==g->impostor_index || !g->bots[i].alive || g->bots[i].role!=AI_CREWMATE ||
           g->bots[i].room!=im->room) continue;
        for(j=0;j<g->bot_count;j++)
            if(j!=g->impostor_index && j!=i && g->bots[j].alive && g->bots[j].room==im->room) ++witnesses;
        if(witnesses==0) { target=i; break; }
    }
    if(target>=0) {
        int victim_room=g->bots[target].room;
        g->bots[target].alive=0; g->bodies=1; g->body_room=victim_room;
        g->body_victim=target; g->impostor_cooldown=35;
        snprintf(g->event,sizeof(g->event),"Un équipier a été éliminé dans %s.",ai_room_name(victim_room));
        return;
    }
    if(g->human_alive&&g->human_room==im->room){int witnesses=0;for(j=0;j<g->bot_count;j++)if(j!=g->impostor_index&&g->bots[j].alive&&g->bots[j].room==im->room)++witnesses;if(witnesses==0){g->human_alive=0;g->bodies=1;g->body_room=g->human_room;g->body_victim=g->bot_count;g->impostor_cooldown=35;set_event(g,"Le joueur a été éliminé.");return;}}
    for(i=0;i<g->bot_count;i++)
        if(i!=g->impostor_index && g->bots[i].alive && g->bots[i].role==AI_CREWMATE &&
           (links[im->room]&(1u<<g->bots[i].room))) {
            im->target_room=g->bots[i].room;
            return;
        }
    if(g->tick%12==0) {
        int options[AI_ROOM_COUNT], count=0, j;
        for(j=0;j<AI_ROOM_COUNT;j++) if(links[im->room]&(1u<<j)) options[count++]=j;
        if(count>0) im->target_room=options[random_range(im,count)];
    }
}
static void discover_body(AiGame *g) {
    int i;
    if(!g->bodies) return;
    for(i=0;i<g->bot_count;i++) {
        if(i==g->impostor_index || !g->bots[i].alive || g->bots[i].room!=g->body_room) continue;
        begin_meeting(g,i,g->body_victim);
        g->bodies=0;
        return;
    }
}
static void try_emergency_meeting(AiGame *g) {
    int i,j;
    if(g->emergency_meeting_used || g->tick<120 || g->phase!=AI_PLAYING) return;
    for(i=0;i<g->bot_count;i++) {
        if(i==g->impostor_index || !g->bots[i].alive) continue;
        for(j=0;j<=g->bot_count;j++) {
            if(i!=j && entity_alive(g,j) && g->bots[i].suspicion[j]>=55) {
                g->emergency_meeting_used=1;
                begin_meeting(g,i,-1);
                return;
            }
        }
    }
}

static int find_body_room_suspect(const AiGame *g, const AiBot *speaker) {
    int j, best=-1, best_age=9999;
    if(g->body_room<0) return -1;
    for(j=0;j<=g->bot_count;j++) {
        int age;
        if(j==g->reporter || !speaker->alive || !entity_alive(g,j) ||
           speaker->last_seen_tick[j]<0 || speaker->last_seen_room[j]!=g->body_room) continue;
        age=g->tick-speaker->last_seen_tick[j];
        if(age>=0 && age<best_age && age<=48) { best=j; best_age=age; }
    }
    return best;
}

static int contains_word_ci(const char *text, const char *word) {
    int i,j;
    if(!text || !word || !word[0]) return 0;
    for(i=0;text[i];i++) {
        for(j=0;word[j] && text[i+j];j++) {
            char a=text[i+j], b=word[j];
            if(a>='A'&&a<='Z') a=(char)(a-'A'+'a');
            if(b>='A'&&b<='Z') b=(char)(b-'A'+'a');
            if(a!=b) break;
        }
        if(!word[j]) return 1;
    }
    return 0;
}

/* Each reply is based on this bot's own evidence, personality and the latest
   player contribution. Bots never receive the hidden impostor identity. */
static void discussion_line(AiGame *g, int turn) {
    int order[AI_BOT_COUNT], count=0, i, speaker, target=-1;
    int age=0, strength=0;
    char line[112];
    AiBot *b;
    const AiVoice *voice;
    for(i=0;i<g->bot_count;i++)
        if(g->bots[i].alive && i!=g->reporter) order[count++]=i;
    if(count==0) return;
    speaker=order[(turn+(g->reporter>=0?g->reporter:0))%count];
    b=&g->bots[speaker];
    voice=&voices[b->personality];

    /* A bot answers a fresh player message once, using its own temperament. */
    if(g->player_message_replies<g->player_message_count) {
        const char *reply;
        ++g->player_message_replies;
        if(contains_word_ci(g->last_player_message,"suspect") ||
           contains_word_ci(g->last_player_message,"imposteur") ||
           contains_word_ci(g->last_player_message,"accuse") ||
           contains_word_ci(g->last_player_message,"coupable")) {
            if(b->personality==1 || b->personality==4)
                reply="je veux savoir sur quel indice tu te bases avant de suivre cette accusation.";
            else if(b->personality==3)
                reply="il faut vérifier cette accusation avec les déplacements observés.";
            else
                reply="qui d'autre peut confirmer ce que tu avances ?";
        } else if(contains_word_ci(g->last_player_message,"où") ||
                  contains_word_ci(g->last_player_message,"ou ") ||
                  contains_word_ci(g->last_player_message,"preuve") ||
                  contains_word_ci(g->last_player_message,"quand")) {
            if(b->personality==3)
                reply="je peux comparer les lieux et les horaires avec mes observations.";
            else if(b->personality==1)
                reply="bonne question, quelqu'un doit donner un détail vérifiable.";
            else
                reply="je n'ai pas toute la réponse, mais il faut confronter nos souvenirs.";
        } else if(contains_word_ci(g->last_player_message,"innocent") ||
                  contains_word_ci(g->last_player_message,"pas moi") ||
                  contains_word_ci(g->last_player_message,"j'étais") ||
                  contains_word_ci(g->last_player_message,"jetais")) {
            if(b->personality==4)
                reply="tout le monde peut se défendre ; il nous faut quelque chose de concret.";
            else if(b->personality==3)
                reply="ton alibi doit correspondre aux déplacements que nous avons vus.";
            else
                reply="d'accord, mais quelqu'un peut-il confirmer ton trajet ?";
        } else {
            if(b->personality==1)
                reply="je t'ai entendu, mais je veux un fait précis avant de changer d'avis.";
            else if(b->personality==2)
                reply="ça ajoute un élément à la discussion ; voyons si les autres l'ont aussi remarqué.";
            else if(b->personality==3)
                reply="je vais comparer ça avec les lieux et les horaires que j'ai notés.";
            else
                reply="je prends en compte ce que tu dis, mais je veux recouper les versions.";
        }
        if(b->role==AI_IMPOSTOR && b->personality==4)
            snprintf(line,sizeof(line),"%s je comprends ton point, mais ne nous emballons pas sans preuve.",voice->opening[random_range(b,5)]);
        else
            snprintf(line,sizeof(line),"%s %s",voice->opening[random_range(b,5)],reply);
        add_chat(g,speaker,0,line);
        return;
    }

    /* First priority: a recent personal sighting close to the reported body. */
    target=find_body_room_suspect(g,b);
    if(target>=0) {
        age=g->tick-b->last_seen_tick[target];
        strength=(age<=16)?24:14;
        switch(random_range(b,3)) {
            case 0: snprintf(line,sizeof(line),"%s j'ai vu %s près de %s il y a %d tours.",
                     voice->opening[random_range(b,5)],entity_name(g,target),
                     ai_room_name(b->last_seen_room[target]),age); break;
            case 1: snprintf(line,sizeof(line),"%s le dernier passage que j'ai noté : %s, vers %s.",
                     voice->opening[random_range(b,5)],entity_name(g,target),
                     ai_room_name(b->last_seen_room[target])); break;
            default: snprintf(line,sizeof(line),"%s %s se trouvait dans %s peu avant le signalement.",
                     voice->opening[random_range(b,5)],entity_name(g,target),
                     ai_room_name(b->last_seen_room[target])); break;
        }
        publish_claim(g,speaker,target,strength);
    } else if(g->public_target>=0 && g->public_target!=speaker &&
              entity_alive(g,g->public_target) &&
              g->tick-g->public_claim_tick<=24 &&
              random_range(b,100)<(b->personality==4?78:55)) {
        target=g->public_target;
        if(b->suspicion[target]>=35) {
            snprintf(line,sizeof(line),"%s %s, je garde %s dans ma liste : son passage reste à éclaircir.",
                     voice->opening[random_range(b,5)],
                     voice->agree[random_range(b,5)],entity_name(g,target));
            publish_claim(g,speaker,target,8);
        } else {
            snprintf(line,sizeof(line),"%s %s, mais je voudrais un autre témoignage avant de conclure.",
                     voice->opening[random_range(b,5)],voice->uncertain[random_range(b,5)]);
        }
    } else {
        int freshest=-1, freshest_age=9999;
        for(i=0;i<=g->bot_count;i++) {
            int seen_age;
            if(i==speaker || !entity_alive(g,i) || b->last_seen_tick[i]<0) continue;
            seen_age=g->tick-b->last_seen_tick[i];
            if(seen_age>=0 && seen_age<freshest_age) { freshest=i; freshest_age=seen_age; }
        }
        if(freshest>=0 && random_range(b,100)<72) {
            switch(random_range(b,4)) {
                case 0: snprintf(line,sizeof(line),"%s j'ai croisé %s dans %s il y a %d tours, sans voir ce qu'il faisait.",
                         voice->opening[random_range(b,5)],entity_name(g,freshest),
                         ai_room_name(b->last_seen_room[freshest]),freshest_age); break;
                case 1: snprintf(line,sizeof(line),"%s mon dernier souvenir : %s était vers %s.",
                         voice->opening[random_range(b,5)],entity_name(g,freshest),
                         ai_room_name(b->last_seen_room[freshest])); break;
                case 2: snprintf(line,sizeof(line),"%s quelqu'un a-t-il recroisé %s depuis %s ?",
                         voice->opening[random_range(b,5)],entity_name(g,freshest),
                         ai_room_name(b->last_seen_room[freshest])); break;
                default: snprintf(line,sizeof(line),"%s je peux seulement confirmer avoir vu %s il y a %d tours.",
                         voice->opening[random_range(b,5)],entity_name(g,freshest),freshest_age); break;
            }
        } else {
            switch(random_range(b,4)) {
                case 0: snprintf(line,sizeof(line),"%s j'étais en %s au dernier déplacement. Qui peut confirmer son trajet ?",
                         voice->opening[random_range(b,5)],ai_room_name(b->room)); break;
                case 1: snprintf(line,sizeof(line),"%s je n'ai pas vu le signalement, je préfère écouter les autres avant de voter.",
                         voice->opening[random_range(b,5)]); break;
                case 2: snprintf(line,sizeof(line),"%s on a parlé des soupçons, mais pas encore des tâches terminées.",
                         voice->opening[random_range(b,5)]); break;
                default: snprintf(line,sizeof(line),"%s il nous faut des horaires précis, pas seulement des impressions.",
                         voice->opening[random_range(b,5)]); break;
            }
        }
    }

    if(b->role==AI_IMPOSTOR && g->public_target==speaker) {
        snprintf(line,sizeof(line),"%s cette accusation ne prouve rien. Quelqu'un peut confirmer cette version ?",
                 voice->opening[random_range(b,5)]);
    }
    add_chat(g,speaker,0,line);
}
static void discuss_and_vote(AiGame *g) {
    int i,j,best=-1,best_score=-999;
    ++g->meeting_timer;
    if(g->phase==AI_DISCUSSION) {
        if(g->meeting_timer==2) set_event(g,"Les bots confrontent leurs souvenirs personnels.");
        /* Seven paced speaking turns give the PSP chat time to be read. */
        if(g->meeting_timer==8 || g->meeting_timer==16 ||
           g->meeting_timer==24 || g->meeting_timer==32 ||
           g->meeting_timer==40 || g->meeting_timer==48 ||
           g->meeting_timer==56)
            discussion_line(g,(g->meeting_timer/8)-1);
        if(g->meeting_timer>=68) {
            g->phase=AI_VOTING;
            g->meeting_timer=0;
            memset(g->votes,0,sizeof(g->votes));
            set_event(g,"Les discussions sont terminées : vote.");
        }
    } else if(g->phase==AI_VOTING && g->meeting_timer>=15) {
        for(i=0;i<g->bot_count;i++) if(g->bots[i].alive) {
            int choice=-1,score=-1;
            if(g->bots[i].role==AI_IMPOSTOR) {
                for(j=0;j<=g->bot_count;j++)
                    if(j!=i && entity_alive(g,j) && g->bots[i].suspicion[j]<45)
                        choice=j;
            } else {
                for(j=0;j<=g->bot_count;j++) {
                    int candidate_score;
                    if(j==i || !entity_alive(g,j)) continue;
                    candidate_score=g->bots[i].suspicion[j]+g->bots[i].evidence[j];
                    if(candidate_score>score) { score=candidate_score; choice=j; }
                }
                if(score<28) choice=-1;
            }
            if(choice>=0) ++g->votes[choice];
        }
        for(i=0;i<=g->bot_count;i++)if(entity_alive(g,i)&&g->votes[i]>best_score){best=i;best_score=g->votes[i];}
        if(best>=0&&best_score>0){
            if(best==g->bot_count){g->human_alive=0;g->ejected=best;snprintf(g->event,sizeof(g->event),"Le joueur est éjecté. Rôle : %s.",g->human_role==AI_IMPOSTOR?"IMPOSTEUR":"ÉQUIPIER");}
            else{g->bots[best].alive=0;g->ejected=best;snprintf(g->event,sizeof(g->event),"%s est éjecté. Rôle : %s.",g->bots[best].name,g->bots[best].role==AI_IMPOSTOR?"IMPOSTEUR":"ÉQUIPIER");}
            add_chat(g,-1,1,g->event);
        }else{
            set_event(g,"Personne n'est éjecté : aucun vote décisif.");
            add_chat(g,-1,1,g->event);
        }
        g->phase=AI_PLAYING;
        g->meeting_timer=0;
        if(best>=0&&((best==g->bot_count&&g->human_role==AI_IMPOSTOR)||(best<g->bot_count&&g->bots[best].role==AI_IMPOSTOR)))g->phase=AI_CREW_WIN;
    }
}

void ai_init_count(AiGame *g,const AiLearning *saved_learning,int bot_count){
 int i,j,t;AiLearning preserved;static unsigned int session_rng=0x6D2B79F5u;int has_saved=0;
 if(bot_count<3)bot_count=3;if(bot_count>AI_BOT_COUNT)bot_count=AI_BOT_COUNT;
 if(saved_learning&&saved_learning->magic==AI_LEARNING_MAGIC&&saved_learning->version==AI_LEARNING_VERSION){preserved=*saved_learning;has_saved=1;}
 memset(g,0,sizeof(*g));if(has_saved)g->learning=preserved;else ai_learning_init(&g->learning);
 g->bot_count=bot_count;g->human_alive=1;g->human_room=0;
#ifdef __PSP__
 session_rng^=(unsigned int)sceKernelGetSystemTimeLow();
#endif
 session_rng=session_rng*1664525u+1013904223u;g->impostor_index=(int)((session_rng>>8)%(unsigned int)(bot_count+1));
 g->human_role=(g->impostor_index==bot_count)?AI_IMPOSTOR:AI_CREWMATE;
 for(i=0;i<bot_count;i++){AiBot *b=&g->bots[i];b->name=names[i];b->role=(i==g->impostor_index)?AI_IMPOSTOR:AI_CREWMATE;b->alive=1;b->room=(i*3)%AI_ROOM_COUNT;b->rng=0xC0FFEEu+(unsigned int)i*7919u+(session_rng^(unsigned int)(i*97));b->target_room=(i+2)%AI_ROOM_COUNT;b->personality=i%5;b->confidence=voices[b->personality].confidence;b->last_seen_impostor_room=-1;b->last_seen_impostor_tick=-1;b->task_type=-1;
  for(j=0;j<AI_ENTITY_COUNT;j++){b->last_seen_room[j]=-1;b->last_seen_tick[j]=-1;b->suspicion[j]=0;b->evidence[j]=0;}
  for(t=0;t<AI_TASK_TYPE_COUNT;t++){b->skill[t]=g->learning.skill[i][t];b->task_attempts[t]=g->learning.attempts[i][t];b->task_successes[t]=g->learning.successes[i][t];}
  if(i!=g->impostor_index){g->total_tasks+=AI_TASKS_PER_CREWMATE;choose_task(b);}
 }
 g->phase=AI_PLAYING;g->reporter=-1;g->body_victim=-1;g->ejected=-1;g->winner=-1;g->public_target=-1;g->public_speaker=-1;set_event(g,"The Skeld : agents autonomes initialisés.");
}
void ai_init(AiGame *g,const AiLearning *saved_learning){ai_init_count(g,saved_learning,AI_BOT_COUNT);}
void ai_set_human_state(AiGame *g,int room,int alive){if(room<0)room=0;if(room>=AI_ROOM_COUNT)room=AI_ROOM_COUNT-1;g->human_room=room;g->human_alive=alive?1:0;}
void ai_force_meeting(AiGame *g){if(g->phase==AI_PLAYING){g->emergency_meeting_used=1;begin_meeting(g,g->bot_count,-1);}}
void ai_report_body(AiGame *g,int body_index){if(g->phase==AI_PLAYING&&body_index>=0&&body_index<=g->bot_count){begin_meeting(g,g->bot_count,body_index);g->bodies=0;}}
void ai_human_kill_bot(AiGame *g,int bot_index){int i;if(g->human_role!=AI_IMPOSTOR||bot_index<0||bot_index>=g->bot_count||!g->bots[bot_index].alive)return;g->bots[bot_index].alive=0;g->bodies=1;g->body_room=g->bots[bot_index].room;g->body_victim=bot_index;for(i=0;i<g->bot_count;i++)if(g->bots[i].alive&&g->bots[i].room==g->human_room){g->bots[i].suspicion[g->bot_count]+=45;g->bots[i].evidence[g->bot_count]+=45;}}
void ai_player_vote(AiGame *g,int target_index){if(g->phase==AI_VOTING&&target_index>=0&&target_index<=g->bot_count&&entity_alive(g,target_index))++g->votes[target_index];}
void ai_step(AiGame *g) {
    if(g->phase==AI_CREW_WIN || g->phase==AI_IMPOSTOR_WIN) return;
    ++g->tick;
    if(g->phase==AI_PLAYING) {
        if(g->impostor_cooldown>0) --g->impostor_cooldown;
        move_bots(g);
        if(g->phase!=AI_PLAYING) return;
        observe_encounters(g);
        impostor_action(g);
        discover_body(g);
        try_emergency_meeting(g);
        if(g->phase==AI_PLAYING) {
            if(g->completed_tasks>=g->total_tasks) g->phase=AI_CREW_WIN;
            else if(alive_count(g,AI_CREWMATE)<=alive_count(g,AI_IMPOSTOR))
                g->phase=AI_IMPOSTOR_WIN;
        }
    } else {
        discuss_and_vote(g);
        if(g->phase==AI_PLAYING && alive_count(g,AI_CREWMATE)<=alive_count(g,AI_IMPOSTOR))
            g->phase=AI_IMPOSTOR_WIN;
    }
}
