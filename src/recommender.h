#ifndef RECOMMENDER_H
#define RECOMMENDER_H

#include "common.h"
#include "library.h"
#include "user_data.h"

/* 统计引擎：严格过滤 test_mode，暂停时长不计入，拖尾不计完播 */
void rec_compute_stats(const MediaLibrary *lib, const UserDataStore *store,
                       int user_idx, UserStats *out_stats);

/* 生成本地口味分析摘要文本（标注数据是否充足） */
void rec_build_local_taste_summary(const MediaLibrary *lib, const UserProfile *u,
                                   const UserStats *st, char *out_buf, size_t out_sz);

/* 校验并组装歌单（检查曲目存在性与总时长） */
void rec_finalize_playlist(const MediaLibrary *lib, const char **ids, const char **reasons,
                           int id_count, const char *title, const char *summary,
                           const char *warning, const char *dj_intro,
                           int is_ai_real, int cache_hit, GeneratedPlaylist *out_pl);

/* 2. 自然语言歌单（本地规则引擎 + 支持多轮追加调整，如“保留第1首，其他重新选”） */
void rec_nl_playlist_local(const MediaLibrary *lib, const UserDataStore *store,
                           int user_idx, const char *query,
                           const GeneratedPlaylist *prev_pl,
                           GeneratedPlaylist *out_pl);

/* 3. 私人电台（本地规则构建候选队列 + 根据实时反馈重排） */
void rec_radio_build_queue(const MediaLibrary *lib, const UserDataStore *store,
                           int user_idx, RadioState *radio);
void rec_radio_apply_feedback(const MediaLibrary *lib, UserDataStore *store,
                              int user_idx, RadioState *radio,
                              int current_track_idx, const char *feedback_type);

/* 4. 双人共同歌单（根据 bias 权重结合用户 A 与用户 B 偏好） */
void rec_dual_playlist_local(const MediaLibrary *lib, const UserDataStore *store,
                             DualBias bias, GeneratedPlaylist *out_pl,
                             char *out_shared_summary, size_t shared_sz);

/* 5. 音乐相册联动（结合照片主题 + 用户偏好 + 自然语言微调） */
void rec_photo_music_local(const MediaLibrary *lib, const UserDataStore *store,
                           int user_idx, const char *photo_theme,
                           const char *nl_tweak, GeneratedPlaylist *out_pl);

/* 6. 听歌报告 & 本地 DJ 导语 */
void rec_build_report_summary(const MediaLibrary *lib, const UserProfile *u,
                              const UserStats *st, int weekly,
                              char *out_buf, size_t out_sz);
void rec_build_local_dj_intro(const MediaLibrary *lib, const GeneratedPlaylist *pl,
                              char *out_buf, size_t out_sz);

#endif /* RECOMMENDER_H */
