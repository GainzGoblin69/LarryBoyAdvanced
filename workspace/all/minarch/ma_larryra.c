// Larry Boy Advanced: in the game's achievements, an achievement's comments
// from RetroAchievements and the game's RomM TV contract. See ma_larryra.h.

#define _GNU_SOURCE
#include "ma_larryra.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "defines.h"
#include "api.h"
#include "ra_integration.h"
#include "ma_internal.h"
#include "../nextui/larry.h"

#define COMMENTS_FILE "/tmp/larry-comments.tsv"
#define WRAP_LINES_MAX 600

// ---- small drawing helpers

static int textAt(TTF_Font* f, const char* text, SDL_Color color, int x, int y, int width, int right) {
	if (!text || !text[0] || width <= 0) return 0;
	SDL_Surface* rendered = TTF_RenderUTF8_Blended(f, text, color);
	if (!rendered) return 0;
	int w = rendered->w < width ? rendered->w : width;
	SDL_Rect from = { 0, 0, w, rendered->h };
	SDL_Rect to = { right ? x - w : x, y, w, rendered->h };
	SDL_BlitSurface(rendered, &from, screen, &to);
	SDL_FreeSurface(rendered);
	return w;
}

// Word-wraps text to width into lines (each a malloc'd string). A line that
// starts with \x01 is a heading (drawn brighter). Returns the line count.
static int wrapInto(TTF_Font* f, const char* text, int width, char** lines, int max) {
	int count = 0;
	const char* p = text;
	while (*p && count < max) {
		const char* end = strchr(p, '\n');
		size_t len = end ? (size_t)(end - p) : strlen(p);
		char* para = strndup(p, len);
		if (!para) break;
		if (!para[0]) lines[count++] = strdup("");
		char* rest = para;
		while (*rest && count < max) {
			// the longest run of whole words that fits
			size_t fit = 0, last_space = 0;
			for (size_t i = 1; i <= strlen(rest); i++) {
				char keep = rest[i];
				rest[i] = '\0';
				int w = 0;
				TTF_SizeUTF8(f, rest, &w, NULL);
				rest[i] = keep;
				if (w > width) break;
				fit = i;
				if (keep == ' ' || keep == '\0') last_space = i;
			}
			if (fit == 0) fit = 1;
			size_t cut = (fit < strlen(rest) && last_space > 0) ? last_space : fit;
			while (cut < strlen(rest) && (rest[cut] & 0xC0) == 0x80) cut++; // whole characters
			lines[count++] = strndup(rest, cut);
			rest += cut;
			while (*rest == ' ') rest++;
		}
		free(para);
		if (!end) break;
		p = end + 1;
	}
	return count;
}

static void freeLines(char** lines, int count) {
	for (int i = 0; i < count; i++) free(lines[i]);
}

// Runs a larry-sync command, drawing a waiting line until it ends; B gives
// up. Returns the job's result in out; 1 when it finished, 0 when given up.
static int runWaiting(const char* const* args, const char* title, const char* waiting, LarryJob* out) {
	memset(out, 0, sizeof(*out));
	LarryJob* job = LarryJob_start(args);
	if (!job) {
		snprintf(out->error, sizeof(out->error), "Could not start larry-sync.");
		out->exit_code = -1;
		return 1;
	}
	SDL_Color text = uintToColour(THEME_COLOR4_255);
	int done = 0;
	PAD_reset();
	while (!done) {
		GFX_startFrame();
		PAD_poll();
		LarryJob_snapshot(job, out);
		if (out->finished) {
			done = 1;
			break;
		}
		if (PAD_justPressed(BTN_B)) {
			LarryJob_cancel(job);
			LarryJob_free(job);
			return 0;
		}
		GFX_clear(screen);
		int margin = SCALE1(PADDING * 3);
		textAt(font.large, title, text, margin, margin, screen->w - margin * 2, 0);
		textAt(font.small, waiting, text, margin, screen->h / 2, screen->w - margin * 2, 0);
		GFX_blitButtonGroup((char*[]){ "B", "CANCEL", NULL }, 0, screen, 1);
		GFX_flip(screen);
	}
	LarryJob_free(job);
	return 1;
}

// A scrolling page of wrapped text under a title. B goes back.
static void showText(const char* title, const char* body) {
	int margin = SCALE1(PADDING * 3);
	int width = screen->w - margin * 2;
	char** lines = calloc(WRAP_LINES_MAX, sizeof(char*));
	if (!lines) return;
	int count = wrapInto(font.small, body, width, lines, WRAP_LINES_MAX);
	int line_h = TTF_FontHeight(font.small);
	int top = margin + TTF_FontHeight(font.large) + SCALE1(PADDING);
	int bottom = screen->h - SCALE1(PILL_SIZE + PADDING * 2);
	int visible = (bottom - top) / line_h;
	if (visible < 1) visible = 1;
	int first = 0;
	int dirty = 1;
	SDL_Color text = uintToColour(THEME_COLOR4_255);
	SDL_Color dim = { text.r * 2 / 3, text.g * 2 / 3, text.b * 2 / 3, 255 };
	PAD_reset();
	while (1) {
		GFX_startFrame();
		PAD_poll();
		if (PAD_justPressed(BTN_B)) break;
		int last = count > visible ? count - visible : 0;
		if (PAD_justRepeated(BTN_DOWN) && first < last) { first++; dirty = 1; }
		if (PAD_justRepeated(BTN_UP) && first > 0) { first--; dirty = 1; }
		if (PAD_justRepeated(BTN_RIGHT) && first < last) { first = first + visible > last ? last : first + visible; dirty = 1; }
		if (PAD_justRepeated(BTN_LEFT) && first > 0) { first = first > visible ? first - visible : 0; dirty = 1; }
		if (dirty) {
			GFX_clear(screen);
			textAt(font.large, title, text, margin, margin, width, 0);
			for (int i = 0; i < visible && first + i < count; i++) {
				const char* line = lines[first + i];
				int heading = line[0] == '\x01';
				textAt(font.small, heading ? line + 1 : line, heading ? text : dim, margin, top + i * line_h, width, 0);
			}
			if (count > visible) {
				char where[32];
				snprintf(where, sizeof(where), "%d%%", last ? first * 100 / last : 100);
				textAt(font.tiny, where, dim, margin, bottom + SCALE1(PADDING), width / 3, 0);
			}
			GFX_blitButtonGroup((char*[]){ "B", "BACK", NULL }, 0, screen, 1);
			GFX_flip(screen);
			dirty = 0;
		}
	}
	freeLines(lines, count);
	free(lines);
	PAD_reset();
}

// ---- comments

void LarryRA_comments(uint32_t achievement_id, const char* title) {
	char id[16];
	snprintf(id, sizeof(id), "%u", achievement_id);
	const char* args[] = { "ra-comments", "--achievement", id, "--out", COMMENTS_FILE, NULL };
	LarryJob result;
	if (!runWaiting(args, title, "Reading comments from RetroAchievements...", &result)) return;
	if (result.exit_code != LARRY_EXIT_OK) {
		char message[LARRY_TEXT + 64];
		snprintf(message, sizeof(message), "Couldn't read the comments.\n\n%s",
			result.error[0] ? result.error : "Check Wi-Fi and try again.");
		showText(title, message);
		return;
	}

	FILE* file = fopen(COMMENTS_FILE, "r");
	size_t size = 0;
	char* body = NULL;
	FILE* out = open_memstream(&body, &size);
	int count = 0;
	if (file && out) {
		char line[8192];
		while (fgets(line, sizeof(line), file)) {
			line[strcspn(line, "\r\n")] = '\0';
			char* user = line;
			char* when = strchr(user, '\t');
			if (!when) continue;
			*when++ = '\0';
			char* text = strchr(when, '\t');
			if (!text) continue;
			*text++ = '\0';
			fprintf(out, "%s\x01%s  ·  %s\n%s\n", count ? "\n" : "", user, when, text);
			count++;
		}
	}
	if (file) fclose(file);
	if (out) fclose(out);
	if (!count) showText(title, "No comments on this achievement yet.");
	else showText(title, body ? body : "");
	free(body);
}

// ---- contract

// "2 days 5 hours left", in years and months for long ones.
static void timeLeft(long long end, char* out, size_t size) {
	long long left = end / 1000 - (long long)time(NULL);
	if (left < 60) { snprintf(out, size, "Ending now"); return; }
	long long days = left / 86400, hours = (left % 86400) / 3600, minutes = (left % 3600) / 60;
	long long years = days / 365, months = (days % 365) / 30;
	if (years > 0 && months > 0) snprintf(out, size, "%lld year%s %lld month%s left", years, years == 1 ? "" : "s", months, months == 1 ? "" : "s");
	else if (years > 0) snprintf(out, size, "%lld year%s left", years, years == 1 ? "" : "s");
	else if (days >= 60) snprintf(out, size, "%lld months %lld day%s left", days / 30, days % 30, days % 30 == 1 ? "" : "s");
	else if (days > 0) snprintf(out, size, "%lld day%s %lld hour%s left", days, days == 1 ? "" : "s", hours, hours == 1 ? "" : "s");
	else if (hours > 0) snprintf(out, size, "%lld hour%s %lld min left", hours, hours == 1 ? "" : "s", minutes);
	else snprintf(out, size, "%lld minute%s left", minutes, minutes == 1 ? "" : "s");
}

// The running contract on the game being played, by its RetroAchievements
// id, or its name when that is not known. all is filled; the index or -1.
static int findContract(LarryContracts* all) {
	if (Larry_readContracts(LARRY_CONTRACTS_FILE, all) == 0) return -1;
	uint32_t game = RA_getGameId();
	const char* title = RA_getGameTitle();
	for (int i = 0; i < all->count; i++) {
		LarryContract* c = &all->items[i];
		if (game && c->ra_game_id && (uint32_t)c->ra_game_id == game) return i;
	}
	for (int i = 0; i < all->count; i++) {
		if (title && title[0] && !strcasecmp(all->items[i].game, title)) return i;
	}
	return -1;
}

int LarryRA_hasContract(void) {
	LarryContracts* all = calloc(1, sizeof(LarryContracts));
	if (!all) return 0;
	int found = findContract(all) >= 0;
	free(all);
	return found;
}

static void drawContract(LarryContracts* all, int index, const char* note) {
	LarryContract* c = &all->items[index];
	GFX_clear(screen);
	int margin = SCALE1(PADDING * 3);
	int width = screen->w - margin * 2;
	SDL_Color text = uintToColour(THEME_COLOR4_255);
	SDL_Color dim = { text.r * 2 / 3, text.g * 2 / 3, text.b * 2 / 3, 255 };
	Uint32 bar_back = SDL_MapRGB(screen->format, text.r / 4, text.g / 4, text.b / 4);
	Uint32 bar_fill = SDL_MapRGB(screen->format, 0xE5, 0xB5, 0x30);
	Uint32 bar_mine = SDL_MapRGB(screen->format, text.r, text.g, text.b);

	int y = margin;
	textAt(font.large, "Contract", text, margin, y, width, 0);
	y += TTF_FontHeight(font.large);
	char left[64];
	timeLeft(c->end, left, sizeof(left));
	int left_w = textAt(font.small, left, text, margin + width, y, width, 1);
	textAt(font.small, c->game, dim, margin, y, width - left_w - SCALE1(PADDING * 2), 0);
	y += TTF_FontHeight(font.small) + SCALE1(PADDING / 2);
	char line[300];
	snprintf(line, sizeof(line), "Payout: %s", c->reward[0] ? c->reward : "-");
	textAt(font.small, line, text, margin, y, width, 0);
	y += TTF_FontHeight(font.small) + SCALE1(PADDING * 2);

	int bottom = screen->h - SCALE1(PILL_SIZE + PADDING * 2);
	if (c->standing_count == 0) {
		char body[600];
		snprintf(body, sizeof(body), "%s\n\n%s", c->players, all->with_progress
			? "RetroAchievements didn't answer, so progress isn't shown."
			: "To see everyone's progress, add your RetroAchievements web API key to retroachievements.txt: web api key: YOURKEY");
		char* lines[24];
		int n = wrapInto(font.small, body, width, lines, 24);
		for (int i = 0; i < n && y + TTF_FontHeight(font.small) <= bottom; i++) {
			textAt(font.small, lines[i], dim, margin, y, width, 0);
			y += TTF_FontHeight(font.small);
		}
		freeLines(lines, n);
	}
	else {
		int row_h = TTF_FontHeight(font.medium) + SCALE1(8) + TTF_FontHeight(font.tiny) + SCALE1(PADDING);
		for (int i = 0; i < c->standing_count && y + row_h <= bottom + SCALE1(PADDING); i++) {
			LarryStanding* st = &c->standings[i];
			int mine = all->me[0] && !strcasecmp(st->user, all->me);
			char name[128];
			snprintf(name, sizeof(name), "%d. %s%s", i + 1, st->user, mine ? " (you)" : "");
			char score[96];
			if (st->finished) snprintf(score, sizeof(score), "FINISHED");
			else if (!strcmp(st->unit, "milestones")) snprintf(score, sizeof(score), "%d / %d milestones", st->score, st->total);
			else snprintf(score, sizeof(score), "%d / %d pts", st->score, st->total);
			int score_w = textAt(font.medium, score, i == 0 ? text : dim, margin + width, y, width / 2, 1);
			textAt(font.medium, name, text, margin, y, width - score_w - SCALE1(PADDING), 0);
			y += TTF_FontHeight(font.medium);
			int fill = st->finished ? width : (st->total > 0 ? (int)((long long)width * st->score / st->total) : 0);
			if (fill > width) fill = width;
			SDL_FillRect(screen, &(SDL_Rect){ margin, y + SCALE1(1), width, SCALE1(6) }, bar_back);
			if (fill > 0) SDL_FillRect(screen, &(SDL_Rect){ margin, y + SCALE1(1), fill, SCALE1(6) }, mine ? bar_mine : bar_fill);
			y += SCALE1(8);
			if (st->presence[0]) textAt(font.tiny, st->presence, dim, margin, y, width, 0);
			y += TTF_FontHeight(font.tiny) + SCALE1(PADDING);
		}
	}
	if (note && note[0]) textAt(font.small, note, dim, margin, bottom + SCALE1(PADDING), width / 2, 0);
	GFX_blitButtonGroup((char*[]){ "B", "BACK", NULL }, 0, screen, 1);
	GFX_flip(screen);
}

void LarryRA_contract(void) {
	LarryContracts* all = calloc(1, sizeof(LarryContracts));
	if (!all) return;
	int index = findContract(all);
	if (index < 0) {
		free(all);
		showText("Contract", "No contract is running on this game.");
		return;
	}
	int id = all->items[index].id;

	// fresh standings come in the background; what was last seen shows meanwhile
	const char* args[] = { "contracts", NULL };
	LarryJob* job = Larry_installed() ? LarryJob_start(args) : NULL;
	char note[64];
	snprintf(note, sizeof(note), "%s", job ? "Updating..." : "");
	static LarryJob now;
	int dirty = 1;
	Uint32 drawn = 0;
	PAD_reset();
	while (1) {
		GFX_startFrame();
		PAD_poll();
		if (PAD_justPressed(BTN_B)) break;
		if (job) {
			LarryJob_snapshot(job, &now);
			if (now.finished) {
				snprintf(note, sizeof(note), "%s", now.exit_code == LARRY_EXIT_OK ? "" : "Couldn't update: as last seen");
				LarryJob_free(job);
				job = NULL;
				int again = findContract(all);
				if (again >= 0 && all->items[again].id == id) index = again;
				else {
					free(all);
					showText("Contract", "This contract has ended.");
					return;
				}
				dirty = 1;
			}
		}
		if (SDL_GetTicks() - drawn > 30000) dirty = 1;
		if (dirty && index < all->count) {
			drawContract(all, index, note);
			drawn = SDL_GetTicks();
			dirty = 0;
		}
		GFX_sync();
	}
	if (job) {
		LarryJob_cancel(job);
		LarryJob_free(job);
	}
	free(all);
	PAD_reset();
}
