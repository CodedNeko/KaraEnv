// yt_link.h — 유튜브 링크 정리 (플랫폼 무관, 헤더만)
//  - 영상 링크는 https://www.youtube.com/watch?v=<ID> 로 바꿔 씀: 공유 링크에 붙는 ?si= · &t= · &list= · &pp= 같은 값은 버림
//  - 재생목록만 가리키는 링크(playlist?list=…)는 재생목록 ID 를 돌려줌 → 곡을 골라 예약
#pragma once
#include <cctype>
#include <cstring>
#include <string>

namespace ytlink {

struct Link {
    bool youtube = false;      // 유튜브 주소인가
    std::string videoId;       // 11자 영상 ID (없으면 빈 값)
    std::string listId;        // 재생목록 ID (없으면 빈 값)
    bool playlistOnly() const { return youtube && videoId.empty() && !listId.empty(); }
};

inline bool validVideoId(const std::string& s) {
    if (s.size() != 11) return false;
    for (char c : s) if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
    return true;
}
inline bool validListId(const std::string& s) {
    if (s.size() < 2 || s.size() > 64) return false;
    for (char c : s) if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
    return true;
}
// 자동 생성 믹스(RD…)·내 재생목록 같은 특수 목록은 곡을 고르는 목록으로 보지 않음
inline bool realPlaylist(const std::string& id) {
    return validListId(id) && id.rfind("RD", 0) != 0 && id != "WL" && id != "LL" && id != "LM";
}

inline std::string queryParam(const std::string& q, const char* name) {
    const std::string n = std::string(name) + "=";
    size_t p = 0;
    while (p <= q.size()) {
        size_t e = q.find('&', p); if (e == std::string::npos) e = q.size();
        if (q.compare(p, n.size(), n) == 0) return q.substr(p + n.size(), e - p - n.size());
        if (e >= q.size()) break;
        p = e + 1;
    }
    return {};
}

inline Link parse(const std::string& url0) {
    Link L;
    std::string u = url0;
    while (!u.empty() && isspace((unsigned char)u.back())) u.pop_back();
    while (!u.empty() && isspace((unsigned char)u.front())) u.erase(u.begin());
    size_t s = u.find("://");
    std::string rest = s == std::string::npos ? u : u.substr(s + 3);
    if (s != std::string::npos) {
        std::string scheme = u.substr(0, s); for (auto& c : scheme) c = (char)tolower((unsigned char)c);
        if (scheme != "http" && scheme != "https") return L;
    }
    const size_t hEnd = rest.find_first_of("/?#");
    std::string host = rest.substr(0, hEnd);
    std::string tail = hEnd == std::string::npos ? std::string() : rest.substr(hEnd);
    if (host.find('@') != std::string::npos) return L;
    const size_t colon = host.find(':'); if (colon != std::string::npos) host = host.substr(0, colon);
    for (auto& c : host) c = (char)tolower((unsigned char)c);
    for (const char* pre : {"www.", "m.", "music."}) if (host.rfind(pre, 0) == 0) { host = host.substr(strlen(pre)); break; }
    const bool shortHost = host == "youtu.be";
    if (!shortHost && host != "youtube.com" && host != "youtube-nocookie.com") return L;
    L.youtube = true;
    const size_t hash = tail.find('#'); if (hash != std::string::npos) tail = tail.substr(0, hash);
    const size_t qm = tail.find('?');
    const std::string path = qm == std::string::npos ? tail : tail.substr(0, qm);
    const std::string query = qm == std::string::npos ? std::string() : tail.substr(qm + 1);
    auto seg = [&](size_t from) { const size_t e = path.find('/', from); return path.substr(from, e == std::string::npos ? std::string::npos : e - from); };
    std::string vid;
    if (shortHost) vid = path.size() > 1 ? seg(1) : std::string();
    else if (path == "/watch" || path == "/watch/") vid = queryParam(query, "v");
    else for (const char* pre : {"/shorts/", "/live/", "/embed/", "/v/", "/e/"})
        if (path.rfind(pre, 0) == 0) { vid = seg(strlen(pre)); break; }
    if (vid.empty() && !shortHost) vid = queryParam(query, "v");   // /attribution_link 같은 드문 꼴
    if (validVideoId(vid)) L.videoId = vid;
    const std::string list = queryParam(query, "list");
    if (realPlaylist(list)) L.listId = list;
    return L;
}

inline std::string videoUrl(const std::string& id) { return "https://www.youtube.com/watch?v=" + id; }
inline std::string playlistUrl(const std::string& id) { return "https://www.youtube.com/playlist?list=" + id; }

}  // namespace ytlink
