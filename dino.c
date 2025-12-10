#include <ncurses.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>

// ============== CONSTANTS ==============
#define GRAVITY 0.2f
#define JUMP_FORCE 2.0f
#define FRAME_DELAY 16666  // microseconds (≈60 FPS)
#define ANIMATION_SPEED 6   // frames before switching dino sprite
#define MAX_CACTI 3         // maximum simultaneous cacti

// ============== STRUCTS ==============
typedef struct {
    int x;
    float y;
    float vy;  // vertical velocity
    int on_ground;
} Dino;

typedef struct {
    int x;          // rounded position for drawing/collision
    float xf;       // precise position for sub-pixel speed
    int y;
    int active;
    int height_type;  // 0=normal, 1=tall, 2=short
} Cactus;

typedef struct {
    int shift;      // rounded shift for rendering
    float shiftf;   // precise shift for smooth speed matching
    const char *pattern;
    int length;
} Ground;

typedef struct {
    int score;          // Display score
    float score_accum;  // Accumulated fractional score
    int running;
    float game_speed;   // Difficulty multiplier
    int frames_played;  // Track time for gradual speed increase
} GameState;

// ============== INITIALIZATION ==============
void init_game() {
    initscr();
    noecho();
    curs_set(0);
    nodelay(stdscr, TRUE);
    srand(time(NULL));
}

void init_dino(Dino *dino, int ground_y) {
    dino->x = 25;
    dino->y = ground_y - 4;
    dino->vy = 0.0f;
    dino->on_ground = 1;
}

void init_cactus(Cactus *cactus, int ground_y, int screen_cols) {
    cactus->x = screen_cols;
    cactus->xf = (float)screen_cols;
    cactus->y = ground_y - 1;
    cactus->active = 0;
    cactus->height_type = 0;
}

void init_cacti(Cactus cacti[], int count, int ground_y, int screen_cols) {
    for (int i = 0; i < count; i++) {
        init_cactus(&cacti[i], ground_y, screen_cols);
    }
}

void init_ground(Ground *ground) {
    ground->pattern = "____________________--____---_________----__________-____";
    ground->shift = 0;
    ground->shiftf = 0.0f;
    ground->length = 0;
    while (ground->pattern[ground->length]) {
        ground->length++;
    }
}

void init_game_state(GameState *game) {
    game->score = 0;
    game->score_accum = 0.0f;
    game->running = 1;
    game->game_speed = 1.0f;
    game->frames_played = 0;  // Start counting frames
}

// ============== INPUT HANDLING ==============
void handle_input(Dino *dino, GameState *game) {
    int ch = getch();
    
    if (ch == 'q') {
        game->running = 0;
    }
    
    // Jump only if on ground
    if (ch == ' ' && dino->on_ground) {
        dino->vy = -JUMP_FORCE;
        dino->on_ground = 0;
    }
}

// ============== PHYSICS & UPDATES ==============
void update_dino_physics(Dino *dino, int ground_y) {
    // Apply gravity
    dino->vy += GRAVITY;
    
    // Update position
    dino->y += dino->vy;
    
    // Ground collision
    float ground_position = ground_y - 4;
    if (dino->y >= ground_position) {
        dino->y = ground_position;
        dino->vy = 0.0f;
        dino->on_ground = 1;
    }
}

// Returns cactus type (all stay on ground, just different shapes)
int get_random_cactus_type() {
    return rand() % 3;  // 0, 1, or 2 for different visual types
}

static void spawn_cactus(Cactus *cactus, int screen_cols, int base_y) {
    cactus->active = 1;
    int spawn_offset = rand() % 20;  // 0-19 extra columns
    cactus->x = screen_cols + spawn_offset;
    cactus->xf = (float)cactus->x;
    cactus->y = base_y;
    cactus->height_type = get_random_cactus_type();
}

void update_cacti(Cactus cacti[], int count, int *spawn_timer, int *burst_count,
                  int *burst_gap, int screen_cols, int base_y, float game_speed) {
    // Move existing cacti
    for (int i = 0; i < count; i++) {
        if (cacti[i].active) {
            cacti[i].xf -= 1.0f * game_speed;      // move with fractional speed
            // floor to keep movement monotonic and avoid left/right snapping
            cacti[i].x = (int)cacti[i].xf;
            
            if (cacti[i].x < -5) {
                cacti[i].active = 0;
            }
        }
    }

    // Determine if we can spawn a new cactus (find an inactive slot)
    int slot = -1;
    for (int i = 0; i < count; i++) {
        if (!cacti[i].active) {
            slot = i;
            break;
        }
    }
    if (slot == -1) {
        return; // no free slot
    }

    // Handle burst spawning (back-to-back cacti for thrill)
    if (*burst_count > 0) {
        (*burst_gap)--;
        if (*burst_gap <= 0) {
            spawn_cactus(&cacti[slot], screen_cols, base_y);
            (*burst_count)--;
            // Set small gap for next in burst if any remain
            if (*burst_count > 0) {
                // keep close, but ensure enough gap to jump at higher speeds
                int frames_gap = 10 + rand() % 6;                 // 10-15 frames
                frames_gap = (int)(frames_gap / game_speed);      // scale with speed
                if (frames_gap < 6) frames_gap = 6;               // minimum gap
                *burst_gap = frames_gap;
            }
        }
        return;
    }

    // Regular spawn
    (*spawn_timer)--;
        if (*spawn_timer <= 0) {
        spawn_cactus(&cacti[slot], screen_cols, base_y);

        // Chance to trigger a burst of 1-2 additional cacti (total 2-3)
        if ((rand() % 100) < 40) { // 40% chance to start burst
            *burst_count = 1 + rand() % 2; // 1 or 2 more cacti
                int frames_gap = 10 + rand() % 6;                 // 10-15 frames
                frames_gap = (int)(frames_gap / game_speed);      // scale with speed
                if (frames_gap < 6) frames_gap = 6;               // minimum gap
                *burst_gap = frames_gap;
        } else {
            *burst_count = 0;
        }

        // Reset main spawn timer; shorter at higher speeds
        int base_spawn = 25 + rand() % 90;        // wider random gap
        *spawn_timer = (int)(base_spawn / game_speed);
        if (*spawn_timer < 18) *spawn_timer = 18;  // Minimum gap
    }
}

void update_ground_scroll(Ground *ground, float game_speed) {
    // Match ground speed to cactus speed using sub-pixel accumulation
    ground->shiftf += 1.0f * game_speed;

    // keep shiftf bounded to avoid float blow-up
    while (ground->shiftf >= ground->length) {
        ground->shiftf -= ground->length;
    }
    ground->shift = (int)ground->shiftf;
}

void update_difficulty(GameState *game) {
    // Increase speed based on TIME, not score
    // 60 FPS = 3600 frames per minute
    // Speed increases every 10 seconds (600 frames)
    
    int seconds_played = game->frames_played / 60;  // Assuming 60 FPS
    
    // Increase speed by 0.1 every 10 seconds
    game->game_speed = 1.0f + (seconds_played / 10.0f) * 0.1f;
    
    // Cap maximum speed at 2x
    if (game->game_speed > 2.0f) {
        game->game_speed = 2.0f;
    }
}

// ============== COLLISION DETECTION ==============
int check_collision(Dino *dino, Cactus *cacti, int count) {
    // Hitbox dimensions (slightly forgiving)
    int dino_w = 3;
    int dino_h = 4;
    int cactus_w = 3;
    int cactus_h = 3;
    
    int dino_y_int = (int)dino->y;

    for (int i = 0; i < count; i++) {
        if (!cacti[i].active) continue;

        // Horizontal overlap
        int overlap_x = (dino->x < cacti[i].x + cactus_w) && 
                        (dino->x + dino_w > cacti[i].x);
        
        // Vertical overlap
        int dino_bottom = dino_y_int + dino_h;
        int cactus_top = cacti[i].y;
        int overlap_y = (dino_bottom >= cactus_top);
        
        if (overlap_x && overlap_y) {
            return 1;
        }
    }
    return 0;
}

// ============== RENDERING ==============
void draw_dino_frame_a(int y, int x) {
    mvprintw(y+0, x, "  __");
    mvprintw(y+1, x, " (OO)");
    mvprintw(y+2, x, "/||\\");
    mvprintw(y+3, x, " / \\");
}

void draw_dino_frame_b(int y, int x) {
    mvprintw(y+0, x, "  __");
    mvprintw(y+1, x, " (OO)");
    mvprintw(y+2, x, "/||\\");
    mvprintw(y+3, x, "  \\/");
}

void draw_dino(Dino *dino, int anim_frame) {
    int dy = (int)dino->y;
    
    if (anim_frame == 0) {
        draw_dino_frame_a(dy, dino->x);
    } else {
        draw_dino_frame_b(dy, dino->x);
    }
}

void draw_cactus(Cactus *cactus) {
    if (!cactus->active) return;
    
    // All cacti drawn relative to their Y position (ground level)
    // Different types = different visual appearance, not different heights
    switch(cactus->height_type) {
        case 0:  // Small cactus
            mvprintw(cactus->y - 2, cactus->x, " | ");
            mvprintw(cactus->y - 1, cactus->x, " ||");
            mvprintw(cactus->y - 0, cactus->x, " | ");
            break;
            
        case 1:  // Tall cactus (4 lines high)
            mvprintw(cactus->y - 3, cactus->x, " ^ ");
            mvprintw(cactus->y - 2, cactus->x, " ||");
            mvprintw(cactus->y - 1, cactus->x, " ||");
            mvprintw(cactus->y - 0, cactus->x, " | ");
            break;
            
        case 2:  // Wide cactus
            mvprintw(cactus->y - 2, cactus->x, ">||<");
            mvprintw(cactus->y - 1, cactus->x, " || ");
            mvprintw(cactus->y - 0, cactus->x, "_||_");
            break;
    }
}

void draw_cacti(Cactus cacti[], int count) {
    for (int i = 0; i < count; i++) {
        draw_cactus(&cacti[i]);
    }
}

void draw_ground(Ground *ground, int ground_y, int screen_cols) {
    for (int i = 0; i < screen_cols; i++) {
        int idx = (ground->shift + i) % ground->length;
        mvaddch(ground_y, i, ground->pattern[idx]);
    }
}

void draw_ui(GameState *game) {
    mvprintw(0, 0, "Score: %d", game->score);
    mvprintw(0, 20, "Speed: %.1fx", game->game_speed);
    mvprintw(1, 0, "Press SPACE to jump, 'q' to quit");
}

void render_game(Dino *dino, Cactus cacti[], Ground *ground, 
                 GameState *game, int anim_frame, int ground_y, int cols) {
    clear();
    
    draw_ui(game);
    draw_ground(ground, ground_y, cols);
    draw_cacti(cacti, MAX_CACTI);
    draw_dino(dino, anim_frame);
    
    refresh();
}

// ============== GAME OVER ==============
void game_over(int score) {
    endwin();
    printf("\n");
    printf("╔════════════════════════════╗\n");
    printf("║       GAME OVER!           ║\n");
    printf("╚════════════════════════════╝\n");
    printf("\n  Final Score: %d\n\n", score);
}

// ============== MAIN GAME LOOP ==============
int main() {
    init_game();
    
    // Get screen dimensions
    int rows, cols;
    getmaxyx(stdscr, rows, cols);
    int ground_y = rows - 3;
    
    // Initialize game objects
    Dino dino;
    Cactus cacti[MAX_CACTI];
    Ground ground;
    GameState game;
    
    init_dino(&dino, ground_y);
    init_cacti(cacti, MAX_CACTI, ground_y, cols);
    init_ground(&ground);
    init_game_state(&game);
    
    // Animation state
    int anim_counter = 0;
    int anim_frame = 0;
    int spawn_timer = 20;
    int burst_count = 0;
    int burst_gap = 0;
    
    // Main game loop
    while (game.running) {
        // Count frames for time-based difficulty
        game.frames_played++;
        
        // Handle input
        handle_input(&dino, &game);
        
        // Update difficulty based on TIME (not score)
        update_difficulty(&game);
        
        // Update physics
        update_dino_physics(&dino, ground_y);
        update_cacti(cacti, MAX_CACTI, &spawn_timer, &burst_count, &burst_gap,
                     cols, ground_y - 1, game.game_speed);
        update_ground_scroll(&ground, game.game_speed);
        
        // Update animation
        anim_counter++;
        if (anim_counter >= ANIMATION_SPEED) {
            anim_counter = 0;
            anim_frame = 1 - anim_frame;
        }
        
        // Check collision
        if (check_collision(&dino, cacti, MAX_CACTI)) {
            game_over(game.score);
            return 0;
        }
        
        // Update score with fractional accumulation
        game.score_accum += game.game_speed;
        game.score = (int)game.score_accum;
        
        // Render everything
        render_game(&dino, cacti, &ground, &game, 
                   anim_frame, ground_y, cols);
        
        // Frame rate control
        usleep(FRAME_DELAY);
    }
    
    endwin();
    return 0;
}