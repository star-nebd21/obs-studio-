/*  4 P-2 9Android  file-updater
 *
 *  shared/file-updater  INTERFACE    file-updater.c
 * CURL::libcurllibcurl  deps-android libcurl.a 8.15.0mbedtls
 * CA "obsproject.com" Android
 *  9"+""curl"
 *  update_info_destroy **** ENABLE_SERVICE_UPDATES
 *   rtmp-services-main.c:134 obs_module_unload()     → update_info_destroy()
 *   service-specific/service-ingest.c:140,182        → update_info_create_single() / update_info_destroy()
 *   service-specific/dacast.c:150,154,177
 * "English text" no-op NULL
 *  ingestservice-ingest.c  load_service_data()  da_push_back(, def)
 *
 * update_info_create  rtmp-services-main.c:114
 * #if defined(ENABLE_SERVICE_UPDATES)  static update_info
 * :28 NULL
 *
 *  ingests_refreshed / ingests_loaded  updater
 *  service_ingests_refresh()  dacast_ingests_load_data()  busy-wait 3~5
 *   services.json data/services.json127,825 format_version=5
 * 83  rtmp_common_url()  Twitch / Amazon IVS  "auto"  Dacast
 *  __ANDROID__  load_twitch_data() / load_amazon_ivs_data()
 * ENABLE_SERVICE_UPDATES  Android  ingest  NULL
 */

#include <file-updater/file-updater.h>

update_info_t *update_info_create(const char *log_prefix, const char *user_agent, const char *update_url,
				  const char *local_dir, const char *cache_dir,
				  confirm_file_callback_t confirm_callback, void *param)
{
	UNUSED_PARAMETER(log_prefix);
	UNUSED_PARAMETER(user_agent);
	UNUSED_PARAMETER(update_url);
	UNUSED_PARAMETER(local_dir);
	UNUSED_PARAMETER(cache_dir);
	UNUSED_PARAMETER(confirm_callback);
	UNUSED_PARAMETER(param);
	return NULL;
}

update_info_t *update_info_create_single(const char *log_prefix, const char *user_agent, const char *file_url,
					 confirm_file_callback_t confirm_callback, void *param)
{
	UNUSED_PARAMETER(log_prefix);
	UNUSED_PARAMETER(user_agent);
	UNUSED_PARAMETER(file_url);
	UNUSED_PARAMETER(confirm_callback);
	UNUSED_PARAMETER(param);
	return NULL;
}

void update_info_destroy(update_info_t *info)
{
	UNUSED_PARAMETER(info);
}
