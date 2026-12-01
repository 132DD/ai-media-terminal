#ifndef AI_CLIENT_H
#define AI_CLIENT_H

#include "common.h"
#include "library.h"
#include "user_data.h"

int ai_client_init(const char *base_dir);
void ai_client_cleanup(void);

/* 异步发起 AI 任务（绝不阻塞触屏、播放与返回）。若正在加载同一任务则忽略重复点击 */
int ai_client_request(const char *task, const MediaLibrary *lib,
                      const UserDataStore *store, int user_idx,
                      const UserStats *stats, const char *user_query,
                      const char *extra_ctx);

/* 取消/使当前在途请求过期 */
void ai_client_invalidate_inflight(void);

/* 获取当前结果快照（线程安全） */
void ai_client_get_result(AiResult *out_res);
int ai_client_is_loading(void);

/* 读取本地缓存摘要与 DJ 导语缓存 */
int ai_client_load_cached_analysis(const char *user_id, char *out_buf, size_t out_sz);
void ai_client_save_cached_analysis(const char *user_id, const char *text);

int ai_client_load_dj_cache(const char *key, char *out_buf, size_t out_sz);
void ai_client_save_dj_cache(const char *key, const char *intro);

/* 查看当前 AI 配置摘要（不泄露密钥） */
void ai_client_get_config_summary(char *out_buf, size_t out_sz);

#endif /* AI_CLIENT_H */
