/* War and peace between the players (peace.c), shown and changed by the window (peace_view.c). */
#ifndef S4R_PEACE_H
#define S4R_PEACE_H

#include <stdbool.h>
#include <stdint.h>

#define PEACE_PLAYERS 9         /* 1 the first */
#define TICKS_MINUTE 840u
#define PEACE_OPEN 0xffffffffu  /* until somebody declares war */

typedef enum { PEACE_NONE, PEACE_WAR, PEACE_OFFER, PEACE_OFF, PEACE_SEASON, PEACE_REFUSE, PEACE_DEMAND, PEACE_PAY, PEACE_ACCEPT } PeaceOrder;
typedef enum { NEWS_DECLARED, NEWS_WAR, NEWS_OFFER, NEWS_REFUSED, NEWS_PEACE, NEWS_DEMAND, NEWS_PAID, NEWS_UNPAID, NEWS_TRESPASS, NEWS_WITHDRAWN } PeaceNews;

/* a tribute is a good and a number in one value; an order carries it above the player's number */
#define TRIBUTE(good, number) ((uint32_t)(good) | (uint32_t)(number) << 8)
#define TRIBUTE_GOOD(t) ((t) & 0xffu)
#define TRIBUTE_NUMBER(t) ((t) >> 8)
#define TRIBUTE_MOST 40u
#define PEACE_TO(p, tribute) ((p) | (tribute) << 4)

static inline bool peace_player(uint32_t p) { return p > 0 && p < PEACE_PLAYERS; }
/* the game's own table, also without this patch */
bool at_war(uint32_t p, uint32_t q);
/* are there terms between these two, and until which tick: 0 war, PEACE_OPEN, else war is declared */
bool peace_between(uint32_t p, uint32_t q);
/* out of the game: nothing to agree on any more */
bool peace_beaten(uint32_t p);
/* of one team when the game began: allies as long as there is peace between them */
bool peace_mates(uint32_t p, uint32_t q);
uint32_t peace_until(uint32_t p, uint32_t q);
bool peace_offered(uint32_t from, uint32_t to);
/* what one asks of the other for the peace that one offered: a tribute, 0 none */
uint32_t peace_demand(uint32_t from, uint32_t to);
/* goods of a kind a player could give away now: in storages, at producers and on the ground */
uint32_t peace_stock(uint32_t p, uint32_t good);
/* until which tick the soldiers of one must be off the land of the other, a computer player; 0: none are there */
uint32_t peace_leave(uint32_t from, uint32_t to);
bool peace_running(void);
/* the season this game began in, in thousandths: rolled by the host, kept in the save (world.c) */
uint32_t season_start(void);
void peace_load(uint32_t stream);
void peace_send(PeaceOrder order, uint32_t to);
void order_send(uint32_t number, uint32_t first, uint32_t second);
/* dark_tribe.c: what a house costs the Dark Tribe in mana, 0 nothing */
uint32_t dark_tribe_price(uint32_t kind);
/* peace_view.c, points in GUI lines */
void peace_news(PeaceNews what, uint32_t from, uint32_t to, uint32_t tribute);
void peace_draw(void);
void peace_place_clock(void);
bool peace_at(int x, int y);
bool peace_pointer(uint32_t code, int x, int y);

#endif
