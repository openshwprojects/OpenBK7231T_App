#include "../hal_ota.h"

#include "../../new_common.h"
#include "../../new_cfg.h"
#include "typedef.h"
#include "flash_pub.h"
//#include "flash.h"
#include "../../logging/logging.h"
#include "../../httpclient/http_client.h"
#include "../../httpserver/new_http.h"
#include "../../driver/drv_public.h"
#include "../../driver/drv_bl_shared.h"
#include "BkDriverFlash.h"
#include "lwip/sockets.h"

static unsigned char *sector = (void *)0;

unsigned int HAL_Beken_OTAPartitionStart(void) {
#if PLATFORM_BK7231N
	// Both BK7231N builds must match the installed bootloader's OTA slot.
	// The FreeRTOS SDK's 2 MB table lists 0x132000 even for BK7231N.
	return 0x12A000;
#else
	bk_logic_partition_t *pt = bk_flash_get_info(BK_PARTITION_OTA);
	if (pt == NULL || pt->partition_length == 0)
		return 0x132000;    // the 2 MB layout, as before
	return pt->partition_start_addr;
#endif
}

unsigned int HAL_Beken_FlashLength(void) {
	unsigned int end = 0, size = 0x100000;
	for (int i = 0; i < BK_PARTITION_MAX; i++) {
		bk_logic_partition_t *pt = bk_flash_get_info((bk_partition_t)i);
		if (pt && pt->partition_length && pt->partition_start_addr + pt->partition_length > end)
			end = pt->partition_start_addr + pt->partition_length;
	}
	while (size < end)
		size <<= 1;
	return size;
}
int sectorlen = 0;
unsigned int addr = 0xff000;
#define SECTOR_SIZE 0x1000
static void store_sector(unsigned int addr, unsigned char *data);
extern void flash_protection_op(UINT8 mode,PROTECT_TYPE type);

// from wlan_ui.c
void bk_reboot(void);

// from flash.c
extern UINT32 flash_read(char *user_buf, UINT32 count, UINT32 address);
extern UINT32 flash_write(char *user_buf, UINT32 count, UINT32 address);
extern UINT32 flash_ctrl(UINT32 cmd, void *parm);

int HAL_FlashRead(char*buffer, int readlen, int startaddr) {
	int res;
	res = flash_read((char*)buffer, readlen, startaddr);
	return res;
}

int init_ota(unsigned int startaddr){
    flash_init();
	  flash_protection_op(FLASH_XTX_16M_SR_WRITE_ENABLE, FLASH_PROTECT_NONE);
    if (startaddr > 0xff000){
        if (sector){
            addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"aborting OTS, sector already non-null");
            return 0;
        }
        sector = os_malloc(SECTOR_SIZE);
        sectorlen = 0;
        addr = startaddr;
        addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"init OTA, startaddr 0x%x", startaddr);
        return 1;
    }
    addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"aborting OTA, startaddr 0x%x < 0xff000", startaddr);
    return 0;
}

void close_ota(){
    addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"");
    if (sectorlen){
        addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"close OTA, additional 0x%x FF added", SECTOR_SIZE - sectorlen);
        memset(sector+sectorlen, 0xff, SECTOR_SIZE - sectorlen);
        sectorlen = SECTOR_SIZE;
        store_sector(addr, sector);
        addr += 1024;
        sectorlen = 0;
    }
    addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"close OTA, addr 0x%x", addr);

    os_free(sector);
    sector = (void *)0;
	  flash_protection_op(FLASH_XTX_16M_SR_WRITE_ENABLE, FLASH_UNPROTECT_LAST_BLOCK);
}

void add_otadata(unsigned char *data, int len)
{
    if (!sector) return;
    //addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"OTA DataRxed start: %02.2x %02.2x len %d", data[0], data[1], len);
    while (len > 0)
    {
        // force it to sleep...  we MUST have some idle task processing
	    // else task memory doesn't get freed

        if (sectorlen < SECTOR_SIZE)
        {
            int lenstore = SECTOR_SIZE - sectorlen;
            if (lenstore > len) 
                lenstore = len;
            memcpy(sector + sectorlen, data, lenstore);
            data += lenstore;
            len -= lenstore;
            sectorlen += lenstore;
            //addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"OTA sector start: %02.2x %02.2x len %d", sector[0], sector[1], sectorlen);
        }

        if (sectorlen == SECTOR_SIZE){
            store_sector(addr, sector);
            addr += SECTOR_SIZE;
            sectorlen = 0;
        } else {
            //addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"OTA sectorlen 0x%x not yet 0x%x", sectorlen, SECTOR_SIZE);
            rtos_delay_milliseconds(10);
        }
    }
}

static void store_sector(unsigned int addr, unsigned char *data){
    //if (!(addr % 0x4000))
    {
      addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"%x", addr);
    }
    //addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"writing OTA, addr 0x%x", addr);
    flash_ctrl(CMD_FLASH_WRITE_ENABLE, (void *)0);
    flash_ctrl(CMD_FLASH_ERASE_SECTOR, &addr);
    flash_ctrl(CMD_FLASH_WRITE_ENABLE, (void *)0);
    flash_write((char *)data , SECTOR_SIZE, addr);
    OTA_IncrementProgress(SECTOR_SIZE);
}


httprequest_t httprequest;

int myhttpclientcallback(httprequest_t* request){

  //httpclient_t *client = &request->client;
  httpclient_data_t *client_data = &request->client_data;

  // NOTE: Called from the client thread, beware
  //It is not clear if we can just update total_bytes instead of incrementing. Maintaining previous behavior.
  OTA_SetTotalBytes(OTA_GetTotalBytes() + request->client_data.response_buf_filled);

  switch(request->state){
    case 0: // start
      //init_ota(0xff000);

      init_ota(START_ADR_OF_BK_PARTITION_OTA);
      addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"\rmyhttpclientcallback state %d total %d/%d", request->state, OTA_GetTotalBytes(), request->client_data.response_content_len);
      break;
    case 1: // data
      if (request->client_data.response_buf_filled){
        unsigned char *d = (unsigned char *)request->client_data.response_buf;
        int l = request->client_data.response_buf_filled;
        add_otadata(d, l);
      }
      break;
    case 2: // ended, write any remaining bytes to the sector
      close_ota();
      OTA_ResetProgress();
      addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"\rmyhttpclientcallback state %d total %d/%d", request->state, OTA_GetTotalBytes(), request->client_data.response_content_len);

      addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"Rebooting in 1 seconds...");

      // record this OTA
      CFG_IncrementOTACount();
      // make sure it's saved before reboot
	  CFG_Save_IfThereArePendingChanges();
#if ENABLE_BL_SHARED
      if (DRV_IsMeasuringPower())
      {
        BL09XX_SaveEmeteringStatistics();
      }
#endif
	  DRV_SavePowerMeterDriverStatistics();
      rtos_delay_milliseconds(1000);
      bk_reboot();
      break;
  }

  //rtos_delay_milliseconds(500);

  if (request->state == 2){
    //os_free(client_data->response_buf);
    client_data->response_buf = (void*)0;
    client_data->response_buf_len = 0;
  }
  //rtos_delay_milliseconds(100);

  return 0;
}

  // NOTE: these MUST persist
// note: url must have a '/' after host, else it can;t parse it..
static char url[256] = "http://raspberrypi:1880/firmware";
static const char *header = "";
static char *content_type = "text/csv";
static char *post_data = "";
#define BUF_SIZE 2048

char *http_buf = (void *)0;

// Set once a fetch's thread is started. Every way the fetch ends restarts the
// device (myhttpclientcallback, state 2), so it is never cleared; request->state
// is no guide, being 0 both before a fetch and while it connects, and a second
// fetch would reset the request under the first one's thread.
static int http_ota_started = 0;

int otarequest(const char *urlin){
  httprequest_t *request = &httprequest;
  if (http_ota_started){
    addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"********************http in progress, not starting another");
    return -1;
  }

  strncpy(url, urlin, sizeof(url));

  OTA_SetTotalBytes(0);
  memset(request, 0, sizeof(*request));
  httpclient_t *client = &request->client;
  httpclient_data_t *client_data = &request->client_data;

  if (http_buf == (void *)0){
    http_buf = os_malloc(BUF_SIZE+1);
    if (http_buf == (void *)0) {
        addLogAdv(LOG_INFO, LOG_FEATURE_OTA,"startrequest Malloc failed.");
        return -1;
    }
    memset(http_buf, 0, BUF_SIZE);
  }
  client_data->response_buf = http_buf;  //Sets a buffer to store the result.
  client_data->response_buf_len = BUF_SIZE;  //Sets the buffer size.
  HTTPClient_SetCustomHeader(client, header);  //Sets the custom header if needed.
  client_data->post_buf = post_data;  //Sets the user data to be posted.
  client_data->post_buf_len = strlen(post_data);  //Sets the post data length.
  client_data->post_content_type = content_type;  //Sets the content type.
  request->data_callback = &myhttpclientcallback;
  request->port = 80;//HTTP_PORT;
  request->url = url;
  request->method = HTTPCLIENT_GET;
  request->timeout = 10000;
  //+2 Updating ota_status to 0 as before.
  OTA_ResetProgress();
  OTA_IncrementProgress(1);
  http_ota_started = 1;
  if (HTTPClient_Async_SendGeneric(request) != 0){
    http_ota_started = 0;
    OTA_ResetProgress();
    return -1;
  }
  return 0;
 }

int http_rest_post_flash(http_request_t* request, int startaddr, int maxaddr)
{
	int remaining = request->contentLength;
	int len = request->bodylen;

	if (!request->bodystart || len < 0 || len > remaining || remaining <= 0 ||
		startaddr <= 0xff000 || startaddr > maxaddr || remaining > maxaddr - startaddr)
	{
		return http_rest_error(request, 400, "invalid flash upload length or address");
	}

#if !NEW_TCP_SERVER && LWIP_SO_RCVTIMEO
	// Legacy sockets may have no timeout. Bound the wait before starting a flash write.
#if LWIP_SO_SNDRCVTIMEO_NONSTANDARD
	int timeout = 30000;
#else
	struct timeval timeout = { 30, 0 };
#endif
	if (setsockopt(request->fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout)) < 0)
		return http_rest_error(request, 500, "cannot set upload timeout");
#endif

	if (!init_ota(startaddr))
		return http_rest_error(request, 500, "flash busy");
	if (!sector) {
		close_ota();
		return http_rest_error(request, 500, "no flash buffer");
	}

	add_otadata((unsigned char *)request->bodystart, len);
	remaining -= len;
	while (remaining > 0)
	{
		int count = remaining < request->receivedLenmax ? remaining : request->receivedLenmax;
		len = recv(request->fd, request->received, count, 0);
		if (len <= 0)
		{
			// Release the buffer without padding and writing an unfinished sector.
			sectorlen = 0;
			close_ota();
			return http_rest_error(request, 400, "incomplete flash upload");
		}
		add_otadata((unsigned char *)request->received, len);
		remaining -= len;
	}
	close_ota();
	http_setup(request, httpMimeTypeJson);
	hprintf255(request, "{\"size\":%d}", request->contentLength);
	poststr(request, NULL);
	if (startaddr == START_ADR_OF_BK_PARTITION_OTA)
		CFG_IncrementOTACount();
	return 0;
}
