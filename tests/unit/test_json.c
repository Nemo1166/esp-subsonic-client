/* JSON 解析单元测试：结构体字段映射 / 容错 / 数字 id / 列表 / 释放 */
#include "test.h"
#include "subsonic_priv.h"

#include <string.h>

void test_json(void)
{
    printf("[test_json]\n");

    /* song 全字段 */
    cJSON *obj = cJSON_Parse("{"
                             "\"id\":\"s1\",\"parent\":\"a1\",\"title\":\"T\",\"album\":\"A\","
                             "\"artist\":\"Ar\",\"track\":3,\"year\":2024,\"genre\":\"G\","
                             "\"duration\":180,\"coverArt\":\"c1\",\"size\":12345,"
                             "\"suffix\":\"mp3\",\"contentType\":\"audio/mpeg\",\"bitRate\":320,"
                             "\"playCount\":5,\"rating\":4,\"starred\":true}");
    subsonic_song_t song;
    CHECK(subsonic_parse_song(obj, &song) == ESP_OK);
    CHECK_STR_EQ(song.id, "s1");
    CHECK_STR_EQ(song.parent, "a1");
    CHECK_STR_EQ(song.title, "T");
    CHECK_STR_EQ(song.album, "A");
    CHECK_STR_EQ(song.artist, "Ar");
    CHECK(song.track == 3 && song.year == 2024 && song.duration == 180);
    CHECK_STR_EQ(song.genre, "G");
    CHECK_STR_EQ(song.cover_art, "c1");
    CHECK(song.size == 12345);
    CHECK_STR_EQ(song.suffix, "mp3");
    CHECK_STR_EQ(song.content_type, "audio/mpeg");
    CHECK(song.bit_rate == 320 && song.play_count == 5 && song.rating == 4);
    CHECK(song.starred == true);
    cJSON_Delete(obj);
    subsonic_song_free(&song);
    CHECK(song.id == NULL && song.title == NULL);   /* free 后清空 */

    /* 缺失字段容错（默认值） */
    obj = cJSON_Parse("{\"id\":\"x\"}");
    subsonic_song_t s2;
    CHECK(subsonic_parse_song(obj, &s2) == ESP_OK);
    CHECK_STR_EQ(s2.id, "x");
    CHECK(s2.title == NULL && s2.track == 0 && s2.starred == false);
    cJSON_Delete(obj);
    subsonic_song_free(&s2);

    /* 非对象输入 */
    CHECK(subsonic_parse_song(NULL, &s2) == ESP_ERR_INVALID_ARG);
    obj = cJSON_Parse("\"str\"");
    CHECK(subsonic_parse_song(obj, &s2) == ESP_ERR_INVALID_ARG);
    cJSON_Delete(obj);

    /* musicFolder：数字 id 也转字符串 */
    obj = cJSON_Parse("{\"id\":1,\"name\":\"Music Library\"}");
    subsonic_music_folder_t mf;
    CHECK(subsonic_parse_music_folder(obj, &mf) == ESP_OK);
    CHECK_STR_EQ(mf.id, "1");
    CHECK_STR_EQ(mf.name, "Music Library");
    cJSON_Delete(obj);
    subsonic_free(mf.id);
    subsonic_free(mf.name);

    /* artist */
    obj = cJSON_Parse("{\"id\":\"ar1\",\"name\":\"N\",\"coverArt\":\"ca\",\"albumCount\":9}");
    subsonic_artist_t ar;
    CHECK(subsonic_parse_artist(obj, &ar) == ESP_OK);
    CHECK_STR_EQ(ar.id, "ar1");
    CHECK_STR_EQ(ar.name, "N");
    CHECK_STR_EQ(ar.cover_art, "ca");
    CHECK(ar.album_count == 9);
    cJSON_Delete(obj);
    subsonic_artist_free(&ar);

    /* album */
    obj = cJSON_Parse("{\"id\":\"a1\",\"name\":\"A\",\"artist\":\"Ar\",\"artistId\":\"ar1\","
                      "\"songCount\":10,\"duration\":600,\"year\":2020,\"coverArt\":\"c\",\"starred\":true}");
    subsonic_album_t alb;
    CHECK(subsonic_parse_album(obj, &alb) == ESP_OK);
    CHECK_STR_EQ(alb.id, "a1");
    CHECK_STR_EQ(alb.artist_id, "ar1");
    CHECK(alb.song_count == 10 && alb.duration == 600 && alb.year == 2020);
    CHECK(alb.starred == true);
    cJSON_Delete(obj);
    subsonic_album_free(&alb);

    /* playlist */
    obj = cJSON_Parse("{\"id\":\"p1\",\"name\":\"P\",\"comment\":\"c\",\"owner\":\"o\","
                      "\"songCount\":8,\"duration\":900,\"coverArt\":\"pc\"}");
    subsonic_playlist_t pl;
    CHECK(subsonic_parse_playlist(obj, &pl) == ESP_OK);
    CHECK_STR_EQ(pl.id, "p1");
    CHECK_STR_EQ(pl.comment, "c");
    CHECK_STR_EQ(pl.owner, "o");
    CHECK(pl.song_count == 8 && pl.duration == 900);
    cJSON_Delete(obj);
    subsonic_playlist_free(&pl);

    /* song 列表 */
    obj = cJSON_Parse("{\"song\":[{\"id\":\"s1\",\"title\":\"t1\"},{\"id\":\"s2\",\"title\":\"t2\"}]}");
    cJSON *arr = cJSON_GetObjectItemCaseSensitive(obj, "song");
    subsonic_song_list_t sl;
    CHECK(subsonic_parse_song_list(arr, &sl) == ESP_OK);
    CHECK(sl.count == 2);
    CHECK_STR_EQ(sl.items[0].id, "s1");
    CHECK_STR_EQ(sl.items[1].title, "t2");
    cJSON_Delete(obj);
    subsonic_song_list_free(&sl);
    CHECK(sl.items == NULL && sl.count == 0);

    /* 空/缺失数组 -> 空列表 */
    memset(&sl, 0xAA, sizeof(sl));
    CHECK(subsonic_parse_song_list(NULL, &sl) == ESP_OK);
    CHECK(sl.count == 0 && sl.items == NULL);

    /* getArtists index 嵌套扁平化 */
    obj = cJSON_Parse("{\"index\":["
                      "{\"name\":\"A\",\"artist\":[{\"id\":\"a1\",\"name\":\"Alpha\"}]},"
                      "{\"name\":\"B\",\"artist\":[{\"id\":\"b1\",\"name\":\"Beta\"},{\"id\":\"b2\",\"name\":\"Beta2\"}]}"
                      "]}");
    cJSON *index_arr = cJSON_GetObjectItemCaseSensitive(obj, "index");
    subsonic_artist_list_t arlist;
    CHECK(subsonic_parse_artist_index(index_arr, &arlist) == ESP_OK);
    CHECK(arlist.count == 3);
    CHECK_STR_EQ(arlist.items[0].id, "a1");
    CHECK_STR_EQ(arlist.items[2].name, "Beta2");
    cJSON_Delete(obj);
    subsonic_artist_list_free(&arlist);
}