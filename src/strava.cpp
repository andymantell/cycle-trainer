#include "strava.h"

#include <curl/curl.h>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <thread>
#include <nlohmann/json.hpp>

namespace {

size_t collect(char* p, size_t size, size_t n, void* out) {
  static_cast<std::string*>(out)->append(p, size * n);
  return size * n;
}

// POST form fields to the token endpoint; returns the parsed body.
bool postToken(const std::string& form, nlohmann::json& body, std::string& error, long* statusOut = nullptr) {
  CURL* curl = curl_easy_init();
  if (!curl) return error = "no curl", false;
  std::string reply;
  // $CYCLE_TRAINER_STRAVA_OAUTH: a stand-in token endpoint, for tests.
  const char* env = std::getenv("CYCLE_TRAINER_STRAVA_OAUTH");
  curl_easy_setopt(curl, CURLOPT_URL, env && *env ? env : "https://www.strava.com/oauth/token");
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, form.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &reply);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
  CURLcode rc = curl_easy_perform(curl);
  long status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  curl_easy_cleanup(curl);
  if (rc != CURLE_OK) return error = curl_easy_strerror(rc), false;
  if (statusOut) *statusOut = status;
  body = nlohmann::json::parse(reply, nullptr, false);
  if (status != 200 || body.is_discarded()) return error = "Strava said " + std::to_string(status), false;
  return true;
}

std::string escape(const std::string& s) {
  CURL* curl = curl_easy_init();
  char* e = curl_easy_escape(curl, s.c_str(), int(s.size()));
  std::string out = e ? e : "";
  curl_free(e);
  curl_easy_cleanup(curl);
  return out;
}

void take(const nlohmann::json& b, StravaLink& link) {
  link.accessToken = b.value("access_token", "");
  link.refreshToken = b.value("refresh_token", link.refreshToken);
  link.expiresAt = b.value("expires_at", 0L);
  if (b.contains("athlete") && b["athlete"].is_object())
    link.athlete = b["athlete"].value("firstname", "") + " " + b["athlete"].value("lastname", "");
}

}  // namespace

std::string stravaAuthorizeUrl(const AppConfig& app) {
  return "https://www.strava.com/oauth/authorize?client_id=" + app.stravaClientId +
         "&redirect_uri=http://localhost/exchange_token&response_type=code&approval_prompt=force"
         "&scope=activity:write,read";
}

bool stravaExchangeCode(const AppConfig& app, const std::string& code, StravaLink& link, std::string& error) {
  nlohmann::json b;
  std::string form = "client_id=" + escape(app.stravaClientId) + "&client_secret=" + escape(app.stravaClientSecret) +
                     "&code=" + escape(code) + "&grant_type=authorization_code";
  if (!postToken(form, b, error)) return false;
  take(b, link);
  link.enabled = true;
  return !link.refreshToken.empty() || (error = "no token in reply", false);
}

bool stravaRefresh(const AppConfig& app, StravaLink& link, std::string& error, bool* rejected) {
  if (rejected) *rejected = false;
  if (!link.accessToken.empty() && link.expiresAt - long(std::time(nullptr)) > 3600) return true;
  nlohmann::json b;
  std::string form = "client_id=" + escape(app.stravaClientId) + "&client_secret=" + escape(app.stravaClientSecret) +
                     "&grant_type=refresh_token&refresh_token=" + escape(link.refreshToken);
  long status = 0;
  if (!postToken(form, b, error, &status)) {
    if (rejected) *rejected = status == 400 || status == 401;
    return false;
  }
  take(b, link);  // Strava may hand back a new refresh token; the old one stops working
  return true;
}

namespace {
// GET or (with mime) POST to the API; the parsed reply and HTTP status.
long apiCall(const std::string& url, const std::string& token, curl_mime* (*build)(CURL*, void*), void* ctx,
             nlohmann::json& body, std::string& error) {
  CURL* curl = curl_easy_init();
  if (!curl) return error = "no curl", 0;
  std::string reply, auth = "Authorization: Bearer " + token;
  curl_slist* headers = curl_slist_append(nullptr, auth.c_str());
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &reply);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
  curl_mime* mime = build ? build(curl, ctx) : nullptr;
  if (mime) curl_easy_setopt(curl, CURLOPT_MIMEPOST, mime);
  CURLcode rc = curl_easy_perform(curl);
  long status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  curl_mime_free(mime);
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);
  if (rc != CURLE_OK) return error = curl_easy_strerror(rc), 0;
  body = nlohmann::json::parse(reply, nullptr, false);
  return status;
}

struct UploadForm {
  std::string path, name, externalId;
};

curl_mime* uploadForm(CURL* curl, void* ctx) {
  auto* f = static_cast<UploadForm*>(ctx);
  curl_mime* m = curl_mime_init(curl);
  auto text = [&](const char* key, const std::string& value) {
    curl_mimepart* p = curl_mime_addpart(m);
    curl_mime_name(p, key);
    curl_mime_data(p, value.c_str(), CURL_ZERO_TERMINATED);
  };
  curl_mimepart* file = curl_mime_addpart(m);
  curl_mime_name(file, "file");
  curl_mime_filedata(file, f->path.c_str());
  text("data_type", "fit");
  text("name", f->name);
  text("sport_type", "VirtualRide");
  text("trainer", "1");
  text("external_id", f->externalId);
  return m;
}

// An upload's state from Strava's reply: done, failed for good, or not yet.
bool settle(const nlohmann::json& b, UploadResult& r) {
  if (b.contains("activity_id") && b["activity_id"].is_number()) {
    r.activityId = b["activity_id"].get<long long>();
    r.done = true;
    return true;
  }
  if (b.contains("error") && b["error"].is_string() && !b["error"].get<std::string>().empty()) {
    r.error = b["error"].get<std::string>();
    // Strava already has this ride: as good as done.
    if (r.error.find("duplicate") != std::string::npos) r.done = true, r.error.clear();
    else r.refused = true;
    return true;
  }
  return false;
}
}  // namespace

UploadResult stravaUpload(const std::string& accessToken, const std::string& fitPath, const std::string& name,
                          const std::string& externalId, const std::string& apiIn) {
  std::string api = apiIn;
  if (api.empty()) {
    const char* env = std::getenv("CYCLE_TRAINER_STRAVA_API");
    api = env && *env ? env : "https://www.strava.com/api/v3";
  }
  UploadResult r;
  UploadForm form{fitPath, name, externalId};
  nlohmann::json b;
  long status = apiCall(api + "/uploads", accessToken, uploadForm, &form, b, r.error);
  if (status == 0) return r;
  if (status != 201 && status != 200) {
    if (b.is_object() && settle(b, r)) {
      if (status != 400) r.refused = false;  // a busy or broken Strava isn't a verdict on the file
      return r;
    }
    r.unauthorised = status == 401;
    r.error = "Strava said " + std::to_string(status);
    return r;
  }
  if (b.is_discarded() || !b.contains("id")) return r.error = "no upload id in Strava's reply", r;
  if (settle(b, r)) return r;
  const std::string id = std::to_string(b["id"].get<long long>());
  // Strava asks for polls no more often than once a second.
  for (int i = 0; i < 30; i++) {
    std::this_thread::sleep_for(std::chrono::seconds(2));
    nlohmann::json p;
    std::string err;
    long st = apiCall(api + "/uploads/" + id, accessToken, nullptr, nullptr, p, err);
    if (st == 200 && p.is_object() && settle(p, r)) return r;
  }
  r.error = "Strava is still processing it";
  return r;
}
