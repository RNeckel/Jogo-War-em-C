#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>


#define MAX_NAME 64
#define INITIAL_NEIGHBORS 2
#define MAX_PLAYERS 6
#define MAX_TERRITORIES 100

typedef enum { false, true } bool;

/* Tipos de missão (simples para o trabalho) */
typedef enum {
    MISSION_DOMINATION,    // controlar X territórios
    MISSION_ELIMINATE,     // eliminar jogador Y
    MISSION_CONTINENT      // controlar um "continente" (grupo)
} MissionType;

/* ----- Estruturas ----- */

/* Territory: nó do grafo */
typedef struct Territory {
    int id;
    char name[MAX_NAME];
    int owner;          // player id (0..n-1), -1 se neutro
    int armies;
    struct Territory **neighbors;
    int neighbor_count;
    int neighbor_capacity;
} Territory;

/* Player */
typedef struct Player {
    int id;
    char name[MAX_NAME];
    int alive;          // 1 se ainda no jogo
    int territories_owned;
    MissionType mission_type;
    int mission_param;  // por exemplo, número de territórios ou id do alvo
} Player;

/* Map: coleção de territórios */
typedef struct Map {
    Territory **territories;
    int territory_count;
    int territory_capacity;
} Map;

/* Prototipos de funções (organização) */
Map *create_map();
void free_map(Map *m);
Territory *create_territory(Map *m, const char *name);
void connect_territories(Territory *a, Territory *b);
void print_map(const Map *m);
Player *create_players(int n, Map *m);
void free_players(Player *players);
void assign_initial_ownership(Map *m, Player *players, int nplayers);
void show_player_status(Player *players, int nplayers, const Map *m);
Territory *find_territory_by_name(const Map *m, const char *name);
void attack_action(Player *players, int nplayers, Map *m, int attacker_id);
void move_action(Player *players, int nplayers, Map *m, int player_id);
void fortify_action(Player *players, int nplayers, Map *m, int player_id);
bool check_victory(Player *players, int nplayers, Map *m, int *winner_id);
void assign_random_missions(Player *players, int nplayers, Map *m);
int roll_die(); // 1..6
void free_territory(Territory *t);

/* Pointer to function type for actions */
typedef void (*ActionFn)(Player *, int, Map *, int);

/* ---------------------------
   Implementação
   --------------------------- */

Map *create_map() {
    Map *m = malloc(sizeof(Map));
    if (!m) { perror("malloc"); exit(1); }
    m->territory_capacity = 8;
    m->territory_count = 0;
    m->territories = calloc(m->territory_capacity, sizeof(Territory *));
    if (!m->territories) { perror("calloc"); exit(1); }
    return m;
}

void ensure_territory_capacity(Map *m) {
    if (m->territory_count >= m->territory_capacity) {
        m->territory_capacity *= 2;
        m->territories = realloc(m->territories, m->territory_capacity * sizeof(Territory *));
        if (!m->territories) { perror("realloc"); exit(1); }
    }
}

Territory *create_territory(Map *m, const char *name) {
    ensure_territory_capacity(m);
    Territory *t = malloc(sizeof(Territory));
    if (!t) { perror("malloc"); exit(1); }
    t->id = m->territory_count;
    strncpy(t->name, name, MAX_NAME-1);
    t->name[MAX_NAME-1] = '\0';
    t->owner = -1;
    t->armies = 1;
    t->neighbor_capacity = INITIAL_NEIGHBORS;
    t->neighbor_count = 0;
    t->neighbors = malloc(sizeof(Territory*) * t->neighbor_capacity);
    if (!t->neighbors) { perror("malloc"); exit(1); }
    m->territories[m->territory_count++] = t;
    return t;
}

void ensure_neighbor_capacity(Territory *t) {
    if (t->neighbor_count >= t->neighbor_capacity) {
        t->neighbor_capacity *= 2;
        t->neighbors = realloc(t->neighbors, t->neighbor_capacity * sizeof(Territory *));
        if (!t->neighbors) { perror("realloc"); exit(1); }
    }
}

void connect_territories(Territory *a, Territory *b) {
    if (!a || !b) return;
    // Add b to a
    for (int i = 0; i < a->neighbor_count; ++i) if (a->neighbors[i] == b) return; // already connected
    ensure_neighbor_capacity(a);
    a->neighbors[a->neighbor_count++] = b;
    // Add a to b
    ensure_neighbor_capacity(b);
    b->neighbors[b->neighbor_count++] = a;
}

void print_map(const Map *m) {
    printf("\nMapa (territórios e adjacências):\n");
    for (int i = 0; i < m->territory_count; ++i) {
        Territory *t = m->territories[i];
        printf("  [%d] %s | owner: %d | armies: %d | neighbors:", t->id, t->name, t->owner, t->armies);
        for (int j = 0; j < t->neighbor_count; ++j) {
            printf(" %s", t->neighbors[j]->name);
            if (j < t->neighbor_count - 1) printf(",");
        }
        printf("\n");
    }
}

/* Encontra território por nome (case-insensitive parcial) */
Territory *find_territory_by_name(const Map *m, const char *name) {
    for (int i = 0; i < m->territory_count; ++i) {
        if (strcasecmp(m->territories[i]->name, name) == 0) return m->territories[i];
    }
    return NULL;
}

Player *create_players(int n, Map *m) {
    if (n <= 0 || n > MAX_PLAYERS) return NULL;
    Player *players = malloc(sizeof(Player) * n);
    if (!players) { perror("malloc"); exit(1); }
    for (int i = 0; i < n; ++i) {
        players[i].id = i;
        snprintf(players[i].name, MAX_NAME, "Jogador %d", i+1);
        players[i].alive = 1;
        players[i].territories_owned = 0;
        players[i].mission_type = MISSION_DOMINATION;
        players[i].mission_param = 0;
    }
    return players;
}

void assign_initial_ownership(Map *m, Player *players, int nplayers) {
    // Round-robin assignment of territories and give 1 extra army to each owned territory
    int p = 0;
    for (int i = 0; i < m->territory_count; ++i) {
        Territory *t = m->territories[i];
        t->owner = p;
        t->armies = 1 + (rand() % 3); // small random armies initially
        players[p].territories_owned++;
        p = (p + 1) % nplayers;
    }
}

void show_player_status(Player *players, int nplayers, const Map *m) {
    printf("\nStatus dos jogadores:\n");
    for (int i = 0; i < nplayers; ++i) {
        printf("  [%d] %s | alive: %d | territories: %d | mission: ", players[i].id, players[i].name, players[i].alive, players[i].territories_owned);
        switch (players[i].mission_type) {
            case MISSION_DOMINATION:
                printf("Dominar %d territórios\n", players[i].mission_param);
                break;
            case MISSION_ELIMINATE:
                printf("Eliminar jogador %d\n", players[i].mission_param);
                break;
            case MISSION_CONTINENT:
                printf("Controlar continente id %d (simulado)\n", players[i].mission_param);
                break;
        }
    }
}

/* Missões simples e aleatórias */
void assign_random_missions(Player *players, int nplayers, Map *m) {
    for (int i = 0; i < nplayers; ++i) {
        int r = rand() % 3;
        players[i].mission_type = (MissionType)r;
        if (r == MISSION_DOMINATION) {
            players[i].mission_param = (m->territory_count * 2) / (3 * nplayers) + 1; // por exemplo
        } else if (r == MISSION_ELIMINATE) {
            int target;
            do { target = rand() % nplayers; } while (target == i);
            players[i].mission_param = target;
        } else if (r == MISSION_CONTINENT) {
            players[i].mission_param = rand() % 3; // id do "continente" (simulado)
        }
    }
}

/* Ataque estilo Risk (dados) simplificado */
int roll_die() {
    return (rand() % 6) + 1;
}

/* Resolve confronto entre attacker e defender com até attacker_dice e defender_dice */
void resolve_battle(Territory *att, Territory *def, int attacker_dice) {
    if (!att || !def) return;
    int defender_dice = (def->armies >= 2) ? 2 : 1;
    if (attacker_dice > 3) attacker_dice = 3;
    if (attacker_dice < 1) attacker_dice = 1;

    int att_rolls[3] = {0,0,0};
    int def_rolls[2] = {0,0};

    for (int i = 0; i < attacker_dice; ++i) att_rolls[i] = roll_die();
    for (int i = 0; i < defender_dice; ++i) def_rolls[i] = roll_die();

    // ordenar decrescente (simples bubble small)
    for (int i = 0; i < attacker_dice-1; ++i)
        for (int j = 0; j < attacker_dice-1-i; ++j)
            if (att_rolls[j] < att_rolls[j+1]) { int tmp=att_rolls[j]; att_rolls[j]=att_rolls[j+1]; att_rolls[j+1]=tmp; }

    for (int i = 0; i < defender_dice-1; ++i)
        for (int j = 0; j < defender_dice-1-i; ++j)
            if (def_rolls[j] < def_rolls[j+1]) { int tmp=def_rolls[j]; def_rolls[j]=def_rolls[j+1]; def_rolls[j+1]=tmp; }

    int comps = (attacker_dice < defender_dice) ? attacker_dice : defender_dice;
    for (int i = 0; i < comps; ++i) {
        if (att_rolls[i] > def_rolls[i]) {
            def->armies--;
            printf("  atacante vence confronto %d > %d (def perde 1)\n", att_rolls[i], def_rolls[i]);
        } else {
            att->armies--;
            printf("  defensor vence confronto %d >= %d (att perde 1)\n", def_rolls[i], att_rolls[i]);
        }
    }
}

/* Ataque CLI */
void attack_action(Player *players, int nplayers, Map *m, int attacker_id) {
    printf("\n--- AÇÃO: ATAQUE (Jogador %d) ---\n", attacker_id+1);
    char from_name[64], to_name[64];
    printf("Digite o territorio de origem (nome): ");
    if (scanf(" %63[^\n]", from_name) != 1) { printf("Entrada inválida.\n"); return; }
    Territory *from = find_territory_by_name(m, from_name);
    if (!from) { printf("Território não encontrado.\n"); return; }
    if (from->owner != attacker_id) { printf("Território não é seu.\n"); return; }
    if (from->armies <= 1) { printf("Tem que ter pelo menos 2 exércitos para atacar.\n"); return; }

    printf("Digite o território alvo (nome): ");
    if (scanf(" %63[^\n]", to_name) != 1) { printf("Entrada inválida.\n"); return; }
    Territory *to = find_territory_by_name(m, to_name);
    if (!to) { printf("Território alvo não encontrado.\n"); return; }
    if (to->owner == attacker_id) { printf("Não pode atacar seu próprio território.\n"); return; }

    // verificar adjacência
    bool adjacent = false;
    for (int i = 0; i < from->neighbor_count; ++i)
        if (from->neighbors[i] == to) { adjacent = true; break; }
    if (!adjacent) { printf("Territórios não são adjacentes.\n"); return; }

    printf("Quantos dados de ataque? (1 a 3, max %d): ", from->armies - 1);
    int dice;
    if (scanf("%d", &dice) != 1) { printf("Entrada inválida.\n"); return; }
    if (dice < 1) dice = 1;
    if (dice > 3) dice = 3;
    if (dice > from->armies - 1) dice = from->armies - 1;

    resolve_battle(from, to, dice);

    // checar se defensor ficou sem exércitos
    if (to->armies <= 0) {
        printf("Território %s conquistado pelo jogador %d!\n", to->name, attacker_id+1);
        int old_owner = to->owner;
        if (old_owner >= 0) {
            players[old_owner].territories_owned--;
            if (players[old_owner].territories_owned == 0) {
                players[old_owner].alive = 0;
                printf("Jogador %d foi eliminado do jogo!\n", old_owner+1);
            }
        }
        to->owner = attacker_id;
        players[attacker_id].territories_owned++;
        // mover pelo menos 1 exército do atacante para o conquistado
        int move = 1;
        if (from->armies - move < 1) move = from->armies - 1;
        from->armies -= move;
        to->armies = move;
    }
}

/* Movimentação simples entre territórios do mesmo dono (se adjacentes) */
void move_action(Player *players, int nplayers, Map *m, int player_id) {
    printf("\n--- AÇÃO: MOVER EXÉRCITOS (Jogador %d) ---\n", player_id+1);
    char from_name[64], to_name[64];
    printf("Origem: ");
    if (scanf(" %63[^\n]", from_name) != 1) return;
    Territory *from = find_territory_by_name(m, from_name);
    if (!from) { printf("Origem não encontrada.\n"); return; }
    printf("Destino: ");
    if (scanf(" %63[^\n]", to_name) != 1) return;
    Territory *to = find_territory_by_name(m, to_name);
    if (!to) { printf("Destino não encontrado.\n"); return; }
    if (from->owner != player_id || to->owner != player_id) { printf("Ambos territorios devem ser seus.\n"); return; }
    // verificar adjacência
    bool adjacent = false;
    for (int i = 0; i < from->neighbor_count; ++i)
        if (from->neighbors[i] == to) { adjacent = true; break; }
    if (!adjacent) { printf("Territórios não são adjacentes.\n"); return; }
    printf("Quantos exércitos mover? (mínimo 1, deixar pelo menos 1 no origem): ");
    int move;
    if (scanf("%d", &move) != 1) { printf("Entrada inválida.\n"); return; }
    if (move < 1 || move >= from->armies) { printf("Movimento inválido. Disponíveis: %d\n", from->armies - 1); return; }
    from->armies -= move;
    to->armies += move;
    printf("Movimento efetuado: %d exércitos de %s para %s\n", move, from->name, to->name);
}

void fortify_action(Player *players, int nplayers, Map *m, int player_id) {
    // função placeholder; poderia ser igual a move_action. Chamamos move_action.
    move_action(players, nplayers, m, player_id);
}

/* Verifica condição de vitória: domina todos os territórios OU completa missão */
bool check_mission_completed(Player *pl, Player *players, int nplayers, Map *m) {
    if (!pl->alive) return false;
    if (pl->mission_type == MISSION_DOMINATION) {
        if (pl->territories_owned >= pl->mission_param) return true;
    } else if (pl->mission_type == MISSION_ELIMINATE) {
        int target = pl->mission_param;
        if (target < 0 || target >= nplayers) return false;
        if (!players[target].alive) return true;
    } else if (pl->mission_type == MISSION_CONTINENT) {
        // Simulação: vencer se tiver >= param*2 territorios (apenas exemplo)
        if (pl->territories_owned >= pl->mission_param * 2 + 3) return true;
    }
    return false;
}

bool check_victory(Player *players, int nplayers, Map *m, int *winner_id) {
    // vitória por dominação total
    int alive_players = 0;
    int last_alive = -1;
    for (int i = 0; i < nplayers; ++i) {
        if (players[i].alive) { alive_players++; last_alive = i; }
    }
    if (alive_players == 1 && last_alive != -1) {
        *winner_id = last_alive;
        return true;
    }
    // vitória por missão
    for (int i = 0; i < nplayers; ++i) {
        if (check_mission_completed(&players[i], players, nplayers, m)) {
            *winner_id = i;
            return true;
        }
    }
    return false;
}

/* Memória libera */
void free_territory(Territory *t) {
    if (!t) return;
    if (t->neighbors) free(t->neighbors);
    free(t);
}

void free_map(Map *m) {
    if (!m) return;
    for (int i = 0; i < m->territory_count; ++i) free_territory(m->territories[i]);
    free(m->territories);
    free(m);
}

void free_players(Player *players) {
    if (!players) return;
    free(players);
}

/* Função para criar um mapa de demonstração (pode ser alterado pelo aluno) */
void build_demo_map(Map *m) {
    Territory *t0 = create_territory(m, "Amazônia");   // 0
    Territory *t1 = create_territory(m, "Nordeste");   // 1
    Territory *t2 = create_territory(m, "Sudeste");    // 2
    Territory *t3 = create_territory(m, "Centro");     // 3
    Territory *t4 = create_territory(m, "Sul");        // 4
    Territory *t5 = create_territory(m, "Andes");      // 5

    connect_territories(t0, t1);
    connect_territories(t0, t3);
    connect_territories(t1, t2);
    connect_territories(t2, t3);
    connect_territories(t2, t4);
    connect_territories(t3, t4);
    connect_territories(t3, t5);
}

/* Menu e fluxo do jogo */
void game_loop(Map *m, Player *players, int nplayers) {
    ActionFn actions[3] = { attack_action, move_action, fortify_action };
    int current = 0;
    int winner = -1;
    while (1) {
        if (!players[current].alive) {
            current = (current + 1) % nplayers;
            continue;
        }
        printf("\n========================\nVez do Jogador %d (%s)\n", current+1, players[current].name);
        show_player_status(players, nplayers, m);
        print_map(m);
        printf("\nEscolha ação:\n 1 - Atacar\n 2 - Mover/Fortificar\n 3 - Pular\n 4 - Sair do jogo (salvar não implementado)\n> ");
        int op;
        if (scanf("%d", &op) != 1) { printf("Entrada inválida\n"); break; }
        if (op == 4) { printf("Saindo do jogo.\n"); break; }
        if (op == 1) {
            attack_action(players, nplayers, m, current);
        } else if (op == 2) {
            move_action(players, nplayers, m, current);
        } else if (op == 3) {
            printf("Jogador %d pulou sua vez.\n", current+1);
        } else {
            printf("Opção inválida.\n");
        }
        // Após ação, checar vitória
        if (check_victory(players, nplayers, m, &winner)) {
            printf("\n>>> JOGADOR %d VENCEU O JOGO! <<<\n", winner+1);
            break;
        }
        current = (current + 1) % nplayers;
    }
}

/* ---------------------------
   Função principal
   --------------------------- */

int main() {
    srand((unsigned)time(NULL));
    printf("=== TechNova - War (simplificado) ===\n");

    Map *map = create_map();
    build_demo_map(map);

    int nplayers;
    printf("Quantos jogadores? (2-%d): ", MAX_PLAYERS);
    if (scanf("%d", &nplayers) != 1 || nplayers < 2 || nplayers > MAX_PLAYERS) {
        printf("Número de jogadores inválido. Usando 2 por padrão.\n");
        nplayers = 2;
    }

    Player *players = create_players(nplayers, map);
    assign_initial_ownership(map, players, nplayers);
    assign_random_missions(players, nplayers, map);

    game_loop(map, players, nplayers);

    /* liberar memória */
    free_players(players);
    free_map(map);
    return 0;
}
