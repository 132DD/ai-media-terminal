#ifndef LIBRARY_H
#define LIBRARY_H

#include "common.h"

typedef struct {
    Track tracks[MAX_TRACKS];
    int track_count;

    VideoItem videos[MAX_VIDEOS];
    int video_count;

    PhotoItem photos[MAX_PHOTOS];
    int photo_count;
} MediaLibrary;

int library_scan(MediaLibrary *lib, const char *base_dir);
int library_find_track_by_id(const MediaLibrary *lib, const char *id);

/* 搜索/按风格筛选，返回匹配的 track 下标列表 */
int library_filter_tracks(const MediaLibrary *lib, const char *query_utf8,
                          const char *genre_filter, int *out_indices, int max_out);

/* 加载与查找带时间戳的 LRC 歌词 */
int library_load_lrc(const char *lrc_path, LyricLine *lines, int max_lines);
const char *library_active_lyric(const LyricLine *lines, int line_count, int pos_ms, int *out_active_idx);

#endif /* LIBRARY_H */
