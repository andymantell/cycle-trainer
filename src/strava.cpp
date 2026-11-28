#include "strava.h"

#include <curl/curl.h>

#include <ctime>
#include <nlohmann/json.hpp>

namespace {

size_t collect(char* p, size_t size, size_t n, void* out) {
  static_cast<std::string*>(out)->append(p, size * n);
  return size * n;
}

// POST form fields to the token endpoint; returns the parsed body.
bool postToken(const std::string& form, nlohmann::json& body, std::string& error) {
  CURL* curl = curl_easy_init();
  if (!curl) return error = "no curl", false;
  std::string reply;
  curl_easy_setopt(curl, CURLOPT_URL, "https://www.strava.com/oauth/token");
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, form.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &reply);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
  CURLcode rc = curl_easy_perform(curl);
  long status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  curl_easy_cleanup(curl);
  if (rc != CURLE_OK) return error = curl_easy_strerror(rc), false;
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

bool stravaRefresh(const AppConfig& app, StravaLink& link, std::string& error) {
  if (!link.accessToken.empty() && link.expiresAt - long(std::time(nullptr)) > 3600) return true;
  nlohmann::json b;
  std::string form = "client_id=" + escape(app.stravaClientId) + "&client_secret=" + escape(app.stravaClientSecret) +
                     "&grant_type=refresh_token&refresh_token=" + escape(link.refreshToken);
  if (!postToken(form, b, error)) return false;
  take(b, link);  // Strava may hand back a new refresh token; the old one stops working
  return true;
}
