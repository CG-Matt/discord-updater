#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <curl/curl.h>
#include <unistd.h>
#include "config.h"
#include "sap.h"

//  --- STRUCTS & ENUMS ---

typedef struct {
    int major;
    int minor;
    int patch;
} Version;

typedef enum {
    MODE_NORMAL = 0,
    MODE_CHECK  = 'c',
} MODE_t;

typedef struct {
    const char* data;
    size_t length;
} str_view;

// --- GLOBAL VARIABLES ---

static FILE* g_log_file = NULL;

//  --- ARGUMENT PARSING ---

int parse(void* dest, const char* arg, sap_arg_t arg_type)
{
    if(arg_type == ARG_TYPE_LONG)
    {
        SAPSetError(SAP_ERR_UNRECOGNISED_OPTION);
        return 0;
    }

    if(arg_type == ARG_TYPE_POSITIONAL)
    {
        SAPSetError(SAP_ERR_UNEXPECTED_ARGUMENT);
        return 0;
    }

    switch(*arg)
    {
        case MODE_CHECK:
            *(char*)dest = *arg;
            break;

        default:
            SAPSetError(SAP_ERR_UNRECOGNISED_OPTION);
            return 0;
    }

    return 1;
}

//  --- LOGGING ---

/**
 * Writes a formatted log line to the log file with the provided level prefix.
 *
 * This macro relies on adjacent string literal concatenation in the
 * `fprintf` format argument, so the first variadic argument must be a string
 * literal. Calls such as `LOG("INFO", "%s", value)` are valid, but using a
 * format string variable is not.
 *
 * @param level String literal log level prefix, such as `"INFO"` or `"ERROR"`.
 * @param ... `fprintf`-style format string and optional arguments.
 */
#define LOG(level, ...) do \
{ \
    if(g_log_file) \
    { \
        fprintf(g_log_file, "[" level "] " __VA_ARGS__); \
        fputc('\n', g_log_file); \
    } \
} while(0)

/**
 * Writes an info log line.
 * @param ... `fprintf`-style format string and optional arguments.
 */
#define Info(...) LOG("INFO", __VA_ARGS__)
/**
 * Writes an error log line.
 * @param ... `fprintf`-style format string and optional arguments.
 */
#define Error(...) LOG("ERROR", __VA_ARGS__)

/**
 * Closes the log file if it is open
 */
static void LogClose(void)
{
    if(g_log_file == NULL) return;
    fclose(g_log_file);
    g_log_file = NULL;
}

//  --- UTILITY FUNCTIONS ---

/**
 * Compares two strings case-insensitively for the first `n` characters.
 * @param s1 First string to compare.
 * @param s2 Second string to compare.
 * @param n Number of characters to compare.
 * @return `true` if both strings are non-NULL and their first `n` characters
 * are equal ignoring case, `false` otherwise.
 */
static bool cistrncmp(const char* s1, const char* s2, size_t n)
{
    if(s1 == NULL || s2 == NULL) return false;

    for(size_t i = 0; i < n; i++)
    {
        if(s1[i] == '\0' || s2[i] == '\0') return false;

        if(tolower((unsigned char)(s1[i])) != tolower((unsigned char)(s2[i]))) return false;
    }

    return true;
}

static str_view ParseLocationString(const char* str)
{
    str_view version = { .data = NULL, .length = 0 };

    if(str == NULL) return version;

    // Skip characters until the last '-' character.
    const char* dash = strrchr(str, '-');
    if(dash == NULL)
    {
        Error("Failed location string parsing. Expected '-' character was not found.");
        return version;
    }

    // Skip characters until the last '.' character.
    const char* dot = strrchr(str, '.');
    if(dot == NULL)
    {
        Error("Failed location string parsing. Expected '.' character was not found.");
        return version;
    }

    // Ensure that the dot is not the first character in the string.
    // This just makes sure that we can do 'dot - 1' safely.
    if(dot == str)
    {
        Error("Position of '.' is invalid.");
        return version;
    }

    // Ensure that the dot is after the dash.
    // Since '.' != '-' then also cannot be equal.
    if(dash > dot)
    {
        Error("Position of '-' is greater than position of '.'.");
        return version;
    }

    // NOTE:
    //   Since 'str' is null terminated, it is safe to do 'dash + 1' and 'dot + 1',
    //   as there must be at least 1 more null-terminating character.

    version.data = dash + 1;
    version.length = (size_t)(dot - version.data);
    return version;
}

/**
 * Parses a version string such at '1.2.3' into a `Version` object.
 * @param dest Destination for version numbers.
 * @param vs String containing the version number.
 * @return `true` if successful, `false` otherwise.
 */
static bool ParseVersionString(Version* dest, const char* vs)
{
    char* end = strchr(vs, '.');

    if(!end)
    {
        Error("Unable to parse discord version.");
        return false;
    }

    *end = '\0';

    dest->major = atoi(vs);
    vs = end + 1;
    end = strchr(vs, '.');

    if(!end)
    {
        Error("Unable to parse discord version.");
        return false;
    }

    dest->minor = atoi(vs);
    vs = end + 1;

    dest->patch = atoi(vs);

    return true;
}

static bool IsUpdateAvailable(Version current, Version available)
{
    if(available.major > current.major) return true;
    if(available.minor > current.minor) return true;
    if(available.patch > current.patch) return true;

    return false;
}

//  --- CURL WRAPPERS AND CALLBACKS ---

/**
 * Wrapper for `curl_easy_init()` that also performs error logging.
 * @return Pointer to initialised `CURL` struct if successful, `NULL` otherwise.
 */
static CURL* CurlInit(void)
{
    CURL* curl = curl_easy_init();
    if(!curl) Error("Failed to start curl instance.");
    return curl;
}

/**
 * Checks whether a CURL failure is considered transient and should be retried.
 * @param err CURL error code returned by `curl_easy_perform()`.
 * @return `true` if the request should be retried, `false` otherwise.
 */
static bool CurlCanRetryOn(CURLcode err)
{
    switch(err)
    {
        case CURLE_COULDNT_RESOLVE_HOST:
        case CURLE_COULDNT_CONNECT:
        case CURLE_OPERATION_TIMEDOUT:
        case CURLE_SEND_ERROR:
        case CURLE_RECV_ERROR:
            return true;

        default:
            return false;
    }
}

/**
 * Executes a configured CURL request until it succeeds or fails permanently.
 * Retryable errors are logged and retried with an increasing delay.
 * @param curl Initialised CURL handle to execute.
 * @return `true` if the request completes successfully, `false` on a non-retryable error.
 */
static bool CurlExecute(CURL* curl)
{
    static const unsigned int retry_delays[] = { 5, 10, 30, 60, 300 };
    static const int retry_delays_size = sizeof(retry_delays) / sizeof(retry_delays[0]);
    size_t attempts = 0;

    while(1)
    {
        CURLcode res = curl_easy_perform(curl);

        if(res == CURLE_OK) return true;

        if(!CurlCanRetryOn(res))
        {
            Error("Failed performing curl request: %s", curl_easy_strerror(res));
            return false;
        }

        size_t delay_idx = attempts < retry_delays_size ? attempts : retry_delays_size - 1;
        unsigned int delay = retry_delays[delay_idx];

        Error("Curl request failed: %s. Retrying in %u seconds...",
            curl_easy_strerror(res), delay
        );

        sleep(delay);
        attempts++;        
    }
}

/**
 * Callback function for CURL to write downloaded data into a file.
 */
static size_t write_file_callback(void* ptr, size_t size, size_t nmemb, void* stream)
{
    return fwrite(ptr, size, nmemb, (FILE*)stream);
}

/**
 * Callback for processing webpage header data.
 */
static size_t header_callback(char* buffer, size_t size, size_t nitems, void* userdata)
{
    // Prefix string to look for
    static const char prefix[] = "location:";

    // Calculate size for return value
    size_t total_size = size * nitems;
    
    // Ensure userdata is not NULL
    if(!userdata) return total_size;

    // Cast the userdata pointer to the provided data type
    char** header_data_ptr = (char**)(userdata);

    // Return early if the buffer size is too small for our needs
    if(total_size < sizeof(prefix) - 1) return total_size;

    // Check that the line in the header is the one we are looking for
    if(!cistrncmp(buffer, prefix, sizeof(prefix) - 1)) return total_size;

    // Free any data that might be allocated
    if(*header_data_ptr) free(*header_data_ptr);

    // Copy data from the header buffer
    *header_data_ptr = malloc(total_size + 1);

    // Check that memory allocation was successful
    if(*header_data_ptr == NULL)
    {
        Error("malloc returned NULL.");
        return total_size;
    }

    strncpy(*header_data_ptr, buffer, total_size);
    (*header_data_ptr)[total_size] = '\0';
    
    return total_size;
}

//  --- MAIN PROGRAM ---

/**
 * Loads the version of discord that is currently installed.
 * @param v Destination for version numbers.
 * @return `true` when successful, `false` otherwise.
 */
static bool LoadInstalledVersion(Version* v)
{
    char version_string[32];

    system("dpkg-query -W -f='${version}' discord 2>/dev/null > " VERSION_FILE_PATH);

    FILE* f = fopen(VERSION_FILE_PATH, "r");
    if(!f)
    {
        Error("Failed to open discord version file: %s", strerror(errno));
        return false;
    }

    bool success = fgets(version_string, sizeof(version_string), f) != NULL;

    fclose(f);
    remove(VERSION_FILE_PATH);

    if(!success)
    {
        Error("Unable to get installed version of discord.");
        return false;
    }

    if(!ParseVersionString(v, version_string)) return false;

    return true;
}

/**
 * Gets the latest version of discord that is available for download.
 * @param v Destination for version numbers.
 * @return `true` when successful, `false` otherwise.
 */
static bool GetAvailableVersion(Version* v)
{
    CURL* curl = CurlInit();
    if(!curl) return false;

    // Header data buffer
    char* header_data = NULL;

    curl_easy_setopt(curl, CURLOPT_URL, DISCORD_UPDATE_URL);
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_callback);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &header_data);

    bool success = CurlExecute(curl);

    curl_easy_cleanup(curl);

    if(!success)
    {
        if(header_data) free(header_data);
        return false;
    }

    // Parse the header data that was saved

    if(!header_data)
    {
        Error("Unable to obtain version data from webpage header.");
        return false;
    }

    str_view version = ParseLocationString(header_data);

    if(version.data == NULL)
    {
        free(header_data);
        return false;
    }

    if(version.length == 0)
    {
        Error("Available version search returned empty string view.");
        free(header_data);
        return false;
    }

    // Since the origin of the data is from a buffer that we control,
    //   casting away the const here is fine.
    ((char*)(version.data))[version.length] = '\0';

    success = ParseVersionString(v, version.data);

    // Free the working buffer
    free(header_data);

    return success;
}

/**
 * Downloads the latest discord.deb file to a file at `path`.
 * @param path File path and name where discord.deb should be downloaded.
 * @return `true` is all operations are successful, `false` otherwise.
 */
static bool DownloadUpdate(const char* path)
{
    FILE* download = fopen(path, "wb");
    if(!download)
    {
        Error("Failed to open download file for writing: %s", strerror(errno));
        return false;
    }

    CURL* curl = CurlInit();

    if(!curl)
    {
        fclose(download);
        remove(path);
        return false;
    }

    curl_easy_setopt(curl, CURLOPT_URL, DISCORD_UPDATE_URL);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, download);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

    CURLcode res = curl_easy_perform(curl);

    fclose(download);
    curl_easy_cleanup(curl);

    if(res != CURLE_OK)
    {
        Error("Update download failed: %s", curl_easy_strerror(res));
        remove(path);
        return false;
    }

    return true;
}

int main(int argc, char** argv)
{
    char mode = 0;

    // Set CLI arg parser callback
    SAPSetCallback(parse);

    // Set up CURL
    curl_global_init(CURL_GLOBAL_ALL);

    // Define local variables
    Version current, available;

    // Set up log file for error / warning logging
    g_log_file = fopen(LOG_FILE_PATH, "w");
    atexit(LogClose);                                   // Ensures log file is closed regardless of time and place of exit

    // Parse provided command line arugments
    if(!SAPParseArguments(&mode, argc - 1, argv + 1))
    {
        Error("Error parsing arguments: %s", SAPGetErrorString());
        return 1;
    }

    // Get the installed version of discord
    if(!LoadInstalledVersion(&current)) return 1;

    // Get the available version of discord from the internet
    if(!GetAvailableVersion(&available)) return 1;
    
    if(mode == MODE_CHECK)
    {
        printf("Current installed version of discord is: %i.%i.%i\n", current.major , current.minor, current.patch);
        printf("Available version of discord is: %i.%i.%i\n", available.major, available.minor, available.patch);
        return 0;
    }

    Info("Current installed version of discord is: %i.%i.%i", current.major , current.minor, current.patch);
    Info("Available version of discord is: %i.%i.%i", available.major, available.minor, available.patch);
    
    // Check if the available version is newer than the current version
    bool update_available = IsUpdateAvailable(current, available);

    if(update_available)
    {
        Info("Downloading newer version...");
        if(!DownloadUpdate(DISCORD_UPDATE_FILE_PATH)) return 1;

        Info("Attempting to install update...");

        int ret = system("pkexec dpkg -i " DISCORD_UPDATE_FILE_PATH);

        remove(DISCORD_UPDATE_FILE_PATH);

        if(ret)
        {
            Error("pkexec failed or was cancelled when updating discord.");
            return 1;
        }

    }

    // Start Discord
    Info("Starting discord...");
    system("nohup discord >/dev/null 2>&1 &");
    return 0;
}
