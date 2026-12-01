#include "user_data.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void init_default_profile(UserProfile *u, const char *id, const char *name)
{
    memset(u, 0, sizeof(*u));
    snprintf(u->id, sizeof(u->id), "%s", id);
    snprintf(u->display_name, sizeof(u->display_name), "%s", name);
    u->volume = 75;
    u->play_mode = MODE_SEQ;
    u->theme = THEME_DARK;
    u->slide_interval_sec = 4;
}

void userdata_init(UserDataStore *store, const char *data_dir)
{
    memset(store, 0, sizeof(*store));
    snprintf(store->data_dir, sizeof(store->data_dir), "%s", data_dir);
    init_default_profile(&store->users[0], "user_a", "用户A");
    init_default_profile(&store->users[1], "user_b", "用户B");
    store->active_user_idx = 0;

    userdata_load_profile(store, 0);
    userdata_load_profile(store, 1);
    userdata_load_playlists(store, 0);
    userdata_load_playlists(store, 1);
    userdata_load_events_for_user(store, store->users[0].id);
}

UserProfile *userdata_active(UserDataStore *store)
{
    return &store->users[store->active_user_idx];
}

const UserProfile *userdata_active_const(const UserDataStore *store)
{
    return &store->users[store->active_user_idx];
}

static void trim_nl(char *s)
{
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

int userdata_save_profile(const UserDataStore *store, int user_idx)
{
    if (!store || user_idx < 0 || user_idx >= 2) return -1;
    const UserProfile *u = &store->users[user_idx];
    char path[320];
    snprintf(path, sizeof(path), "%s/%s.cfg", store->data_dir, u->id);
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;

    fprintf(fp, "display_name=%s\n", u->display_name);
    fprintf(fp, "is_demo=%d\n", u->is_demo);
    fprintf(fp, "onboarded=%d\n", u->onboarded);
    fprintf(fp, "volume=%d\n", u->volume);
    fprintf(fp, "play_mode=%d\n", (int)u->play_mode);
    fprintf(fp, "theme=%d\n", (int)u->theme);
    fprintf(fp, "slide_interval=%d\n", u->slide_interval_sec);
    fprintf(fp, "last_track_id=%s\n", u->last_track_id);
    fprintf(fp, "last_pos_sec=%d\n", u->last_pos_sec);
    fprintf(fp, "is_test_mode=%d\n", u->is_test_mode);

    fprintf(fp, "favs=");
    for (int i = 0; i < u->fav_count; i++) {
        fprintf(fp, "%s%s", i ? "," : "", u->fav_ids[i]);
    }
    fprintf(fp, "\n");

    fprintf(fp, "dislikes=");
    for (int i = 0; i < u->dislike_count; i++) {
        fprintf(fp, "%s%s", i ? "," : "", u->dislike_ids[i]);
    }
    fprintf(fp, "\n");

    fprintf(fp, "pref_genres=");
    for (int i = 0; i < u->pref_genre_count; i++) {
        fprintf(fp, "%s%s", i ? "," : "", u->pref_genres[i]);
    }
    fprintf(fp, "\n");

    fclose(fp);
    return 0;
}

static void parse_csv_list(char *val, char dst[][16], int *cnt, int max_cnt)
{
    *cnt = 0;
    char *p = val;
    while (p && *p && *cnt < max_cnt) {
        char *comma = strchr(p, ',');
        if (comma) *comma = '\0';
        if (*p) {
            snprintf(dst[*cnt], 16, "%s", p);
            (*cnt)++;
        }
        p = comma ? (comma + 1) : NULL;
    }
}

static void parse_csv_genres(char *val, char dst[][32], int *cnt, int max_cnt)
{
    *cnt = 0;
    char *p = val;
    while (p && *p && *cnt < max_cnt) {
        char *comma = strchr(p, ',');
        if (comma) *comma = '\0';
        if (*p) {
            snprintf(dst[*cnt], 32, "%s", p);
            (*cnt)++;
        }
        p = comma ? (comma + 1) : NULL;
    }
}

int userdata_load_profile(UserDataStore *store, int user_idx)
{
    if (!store || user_idx < 0 || user_idx >= 2) return -1;
    UserProfile *u = &store->users[user_idx];
    char path[320];
    snprintf(path, sizeof(path), "%s/%s.cfg", store->data_dir, u->id);
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;

    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        trim_nl(line);
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line;
        char *v = eq + 1;
        if (strcmp(k, "display_name") == 0 && v[0]) snprintf(u->display_name, sizeof(u->display_name), "%s", v);
        else if (strcmp(k, "is_demo") == 0) u->is_demo = atoi(v);
        else if (strcmp(k, "onboarded") == 0) u->onboarded = atoi(v);
        else if (strcmp(k, "volume") == 0) u->volume = atoi(v);
        else if (strcmp(k, "play_mode") == 0) u->play_mode = (PlayMode)atoi(v);
        else if (strcmp(k, "theme") == 0) u->theme = (ThemeMode)atoi(v);
        else if (strcmp(k, "slide_interval") == 0) u->slide_interval_sec = atoi(v);
        else if (strcmp(k, "last_track_id") == 0) snprintf(u->last_track_id, sizeof(u->last_track_id), "%s", v);
        else if (strcmp(k, "last_pos_sec") == 0) u->last_pos_sec = atoi(v);
        else if (strcmp(k, "is_test_mode") == 0) u->is_test_mode = atoi(v);
        else if (strcmp(k, "favs") == 0) parse_csv_list(v, u->fav_ids, &u->fav_count, MAX_TRACKS);
        else if (strcmp(k, "dislikes") == 0) parse_csv_list(v, u->dislike_ids, &u->dislike_count, MAX_TRACKS);
        else if (strcmp(k, "pref_genres") == 0) parse_csv_genres(v, u->pref_genres, &u->pref_genre_count, 8);
    }
    fclose(fp);
    if (u->slide_interval_sec != 2 && u->slide_interval_sec != 4 && u->slide_interval_sec != 6) {
        u->slide_interval_sec = 4;
    }
    return 0;
}

int userdata_is_fav(const UserProfile *u, const char *track_id)
{
    if (!u || !track_id) return 0;
    for (int i = 0; i < u->fav_count; i++) {
        if (strcmp(u->fav_ids[i], track_id) == 0) return 1;
    }
    return 0;
}

int userdata_is_dislike(const UserProfile *u, const char *track_id)
{
    if (!u || !track_id) return 0;
    for (int i = 0; i < u->dislike_count; i++) {
        if (strcmp(u->dislike_ids[i], track_id) == 0) return 1;
    }
    return 0;
}

void userdata_toggle_fav(UserDataStore *store, int user_idx, const char *track_id)
{
    if (!store || user_idx < 0 || user_idx >= 2 || !track_id || !track_id[0]) return;
    UserProfile *u = &store->users[user_idx];
    for (int i = 0; i < u->fav_count; i++) {
        if (strcmp(u->fav_ids[i], track_id) == 0) {
            for (int j = i; j < u->fav_count - 1; j++) {
                snprintf(u->fav_ids[j], 16, "%s", u->fav_ids[j + 1]);
            }
            u->fav_count--;
            userdata_save_profile(store, user_idx);
            return;
        }
    }
    if (u->fav_count < MAX_TRACKS) {
        snprintf(u->fav_ids[u->fav_count++], 16, "%s", track_id);
        /* 收藏自动移除“不感兴趣” */
        userdata_set_dislike(store, user_idx, track_id, 0);
        userdata_save_profile(store, user_idx);
    }
}

void userdata_set_dislike(UserDataStore *store, int user_idx, const char *track_id, int dislike)
{
    if (!store || user_idx < 0 || user_idx >= 2 || !track_id || !track_id[0]) return;
    UserProfile *u = &store->users[user_idx];
    int found = -1;
    for (int i = 0; i < u->dislike_count; i++) {
        if (strcmp(u->dislike_ids[i], track_id) == 0) {
            found = i;
            break;
        }
    }
    if (dislike && found < 0 && u->dislike_count < MAX_TRACKS) {
        snprintf(u->dislike_ids[u->dislike_count++], 16, "%s", track_id);
    } else if (!dislike && found >= 0) {
        for (int j = found; j < u->dislike_count - 1; j++) {
            snprintf(u->dislike_ids[j], 16, "%s", u->dislike_ids[j + 1]);
        }
        u->dislike_count--;
    }
    userdata_save_profile(store, user_idx);
}

void userdata_toggle_pref_genre(UserDataStore *store, int user_idx, const char *genre)
{
    if (!store || user_idx < 0 || user_idx >= 2 || !genre || !genre[0]) return;
    UserProfile *u = &store->users[user_idx];
    for (int i = 0; i < u->pref_genre_count; i++) {
        if (strcmp(u->pref_genres[i], genre) == 0) {
            for (int j = i; j < u->pref_genre_count - 1; j++) {
                snprintf(u->pref_genres[j], 32, "%s", u->pref_genres[j + 1]);
            }
            u->pref_genre_count--;
            u->onboarded = 1;
            userdata_save_profile(store, user_idx);
            return;
        }
    }
    if (u->pref_genre_count < 8) {
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "%s", genre);
        u->onboarded = 1;
        userdata_save_profile(store, user_idx);
    }
}

void userdata_apply_quick_onboarding(UserDataStore *store, int user_idx, const char *preset_name)
{
    if (!store || user_idx < 0 || user_idx >= 2 || !preset_name) return;
    UserProfile *u = &store->users[user_idx];
    u->pref_genre_count = 0;
    u->fav_count = 0;
    u->onboarded = 1;
    u->is_demo = 1; /* 明确标为演示/引导初始偏好 */

    if (strcmp(preset_name, "study_calm") == 0) {
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "纯音乐");
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "Lo-Fi");
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "爵士");
        snprintf(u->fav_ids[u->fav_count++], 16, "L01");
        snprintf(u->fav_ids[u->fav_count++], 16, "L02");
        snprintf(u->fav_ids[u->fav_count++], 16, "L04");
    } else if (strcmp(preset_name, "folk_pop") == 0) {
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "流行");
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "国风");
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "民谣");
        snprintf(u->fav_ids[u->fav_count++], 16, "C01");
        snprintf(u->fav_ids[u->fav_count++], 16, "C02");
        snprintf(u->fav_ids[u->fav_count++], 16, "C04");
    } else { /* energy_elec */
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "电子");
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "流行");
        snprintf(u->pref_genres[u->pref_genre_count++], 32, "国风");
        snprintf(u->fav_ids[u->fav_count++], 16, "C03");
        snprintf(u->fav_ids[u->fav_count++], 16, "C05");
        snprintf(u->fav_ids[u->fav_count++], 16, "L06");
    }
    userdata_save_profile(store, user_idx);
}

int userdata_append_event(UserDataStore *store, const ListenEvent *ev)
{
    if (!store || !ev || !ev->track_id[0]) return -1;
    if (store->event_count < MAX_EVENTS) {
        store->events[store->event_count++] = *ev;
    } else {
        memmove(&store->events[0], &store->events[1], sizeof(ListenEvent) * (MAX_EVENTS - 1));
        store->events[MAX_EVENTS - 1] = *ev;
    }

    char path[320];
    snprintf(path, sizeof(path), "%s/history_%s.log", store->data_dir, ev->user_id);
    FILE *fp = fopen(path, "a");
    if (!fp) return -1;
    fprintf(fp, "%ld\t%s\t%s\t%d\t%d\t%d\t%d\t%d\n",
            (long)ev->timestamp, ev->user_id, ev->track_id,
            ev->listened_sec, ev->track_duration, ev->seeked_to_end,
            (int)ev->end_reason, ev->is_test_mode);
    fclose(fp);
    return 0;
}

int userdata_load_events_for_user(UserDataStore *store, const char *user_id)
{
    if (!store || !user_id) return -1;
    store->event_count = 0;
    char path[320];
    snprintf(path, sizeof(path), "%s/history_%s.log", store->data_dir, user_id);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;

    char line[256];
    while (fgets(line, sizeof(line), fp) && store->event_count < MAX_EVENTS) {
        ListenEvent ev;
        memset(&ev, 0, sizeof(ev));
        long ts = 0;
        int reason = 0;
        if (sscanf(line, "%ld\t%23s\t%15s\t%d\t%d\t%d\t%d\t%d",
                   &ts, ev.user_id, ev.track_id, &ev.listened_sec,
                   &ev.track_duration, &ev.seeked_to_end, &reason,
                   &ev.is_test_mode) == 8) {
            ev.timestamp = (time_t)ts;
            ev.end_reason = (EndReason)reason;
            store->events[store->event_count++] = ev;
        }
    }
    fclose(fp);
    return store->event_count;
}

void userdata_clear_user_data(UserDataStore *store, int user_idx)
{
    if (!store || user_idx < 0 || user_idx >= 2) return;
    char id[24], name[48];
    snprintf(id, sizeof(id), "%s", store->users[user_idx].id);
    snprintf(name, sizeof(name), "%s", store->users[user_idx].display_name);
    init_default_profile(&store->users[user_idx], id, name);
    userdata_save_profile(store, user_idx);
    userdata_save_playlists(store, user_idx);

    char hpath[320];
    snprintf(hpath, sizeof(hpath), "%s/history_%s.log", store->data_dir, id);
    remove(hpath);
    if (store->active_user_idx == user_idx) store->event_count = 0;
}

int userdata_add_to_custom_playlist(UserDataStore *store, int user_idx,
                                    const char *pl_name, const char *track_id)
{
    if (!store || user_idx < 0 || user_idx >= 2 || !pl_name || !track_id) return -1;
    UserProfile *u = &store->users[user_idx];
    CustomPlaylist *pl = NULL;
    for (int i = 0; i < u->playlist_count; i++) {
        if (strcmp(u->playlists[i].name, pl_name) == 0) {
            pl = &u->playlists[i];
            break;
        }
    }
    if (!pl) {
        if (u->playlist_count >= MAX_CUSTOM_PLAYLISTS) return -1;
        pl = &u->playlists[u->playlist_count++];
        memset(pl, 0, sizeof(*pl));
        snprintf(pl->name, sizeof(pl->name), "%s", pl_name);
    }
    for (int i = 0; i < pl->count; i++) {
        if (strcmp(pl->track_ids[i], track_id) == 0) return 0; /* already in */
    }
    if (pl->count >= MAX_PLAYLIST_ITEMS) return -1;
    snprintf(pl->track_ids[pl->count++], 16, "%s", track_id);
    return userdata_save_playlists(store, user_idx);
}

int userdata_save_playlists(const UserDataStore *store, int user_idx)
{
    if (!store || user_idx < 0 || user_idx >= 2) return -1;
    const UserProfile *u = &store->users[user_idx];
    char path[320];
    snprintf(path, sizeof(path), "%s/playlists_%s.txt", store->data_dir, u->id);
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;
    for (int i = 0; i < u->playlist_count; i++) {
        fprintf(fp, "%s|", u->playlists[i].name);
        for (int j = 0; j < u->playlists[i].count; j++) {
            fprintf(fp, "%s%s", j ? "," : "", u->playlists[i].track_ids[j]);
        }
        fprintf(fp, "\n");
    }
    fclose(fp);
    return 0;
}

int userdata_load_playlists(UserDataStore *store, int user_idx)
{
    if (!store || user_idx < 0 || user_idx >= 2) return -1;
    UserProfile *u = &store->users[user_idx];
    u->playlist_count = 0;
    char path[320];
    snprintf(path, sizeof(path), "%s/playlists_%s.txt", store->data_dir, u->id);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    char line[1024];
    while (fgets(line, sizeof(line), fp) && u->playlist_count < MAX_CUSTOM_PLAYLISTS) {
        trim_nl(line);
        char *bar = strchr(line, '|');
        if (!bar) continue;
        *bar = '\0';
        CustomPlaylist *pl = &u->playlists[u->playlist_count++];
        memset(pl, 0, sizeof(*pl));
        snprintf(pl->name, sizeof(pl->name), "%s", line);
        parse_csv_list(bar + 1, pl->track_ids, &pl->count, MAX_PLAYLIST_ITEMS);
    }
    fclose(fp);
    return u->playlist_count;
}

int userdata_recently_played(const UserDataStore *store, const char *user_id,
                             const char *track_id, int within_minutes)
{
    if (!store || !user_id || !track_id) return 0;
    time_t now = time(NULL);
    time_t cutoff = now - (time_t)within_minutes * 60;
    for (int i = store->event_count - 1; i >= 0; i--) {
        const ListenEvent *ev = &store->events[i];
        if (ev->is_test_mode) continue;
        if (strcmp(ev->user_id, user_id) != 0) continue;
        if (ev->timestamp < cutoff) break;
        if (strcmp(ev->track_id, track_id) == 0 && ev->listened_sec >= 2) return 1;
    }
    return 0;
}
