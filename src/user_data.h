#ifndef USER_DATA_H
#define USER_DATA_H

#include "common.h"
#include "library.h"

typedef struct {
    UserProfile users[2];
    int active_user_idx;    /* 0 = user_a, 1 = user_b */

    ListenEvent events[MAX_EVENTS];
    int event_count;

    char data_dir[256];
} UserDataStore;

void userdata_init(UserDataStore *store, const char *data_dir);
UserProfile *userdata_active(UserDataStore *store);
const UserProfile *userdata_active_const(const UserDataStore *store);

int userdata_save_profile(const UserDataStore *store, int user_idx);
int userdata_load_profile(UserDataStore *store, int user_idx);

int userdata_is_fav(const UserProfile *u, const char *track_id);
int userdata_is_dislike(const UserProfile *u, const char *track_id);
void userdata_toggle_fav(UserDataStore *store, int user_idx, const char *track_id);
void userdata_set_dislike(UserDataStore *store, int user_idx, const char *track_id, int dislike);

void userdata_toggle_pref_genre(UserDataStore *store, int user_idx, const char *genre);
void userdata_apply_quick_onboarding(UserDataStore *store, int user_idx, const char *preset_name);

int userdata_append_event(UserDataStore *store, const ListenEvent *ev);
int userdata_load_events_for_user(UserDataStore *store, const char *user_id);
void userdata_clear_user_data(UserDataStore *store, int user_idx);

/* 自建歌单管理 */
int userdata_add_to_custom_playlist(UserDataStore *store, int user_idx,
                                    const char *pl_name, const char *track_id);
int userdata_save_playlists(const UserDataStore *store, int user_idx);
int userdata_load_playlists(UserDataStore *store, int user_idx);

/* 判定某次播放是否最近刚听过 (N 分钟内非测试播放) */
int userdata_recently_played(const UserDataStore *store, const char *user_id,
                             const char *track_id, int within_minutes);

#endif /* USER_DATA_H */
