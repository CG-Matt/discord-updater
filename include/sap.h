#pragma once

// --- ENUMERATIONS ---

typedef enum {
    ARG_TYPE_SHORT =      0b001,    // e.g. -a
    ARG_TYPE_LONG  =      0b010,    // e.g. --arg
    ARG_TYPE_POSITIONAL = 0b100     // e.g. arg
} sap_arg_t;

typedef enum {
    SAP_ERR_UNRECOGNISED_OPTION,
    SAP_ERR_UNEXPECTED_ARGUMENT
} sap_err_t;

// --- TYPE DEFINES ---

typedef int(*parse_callback_t)(void*, const char*, sap_arg_t);

// --- FUNCTIONS ---

/**
 * Parse the arguments provided from the command line.
 * These arguments will be parsed in accordance with the parse callback provided by the user.
 * @param dest Pointer to store data processed by the parser. Will be passed to all callback calls.
 * @param argc The argc of the users program. Please decrement by 1 to remove the program name from the arg list.
 * @param argv The argv of the users program. Please increment by 1 to remove the program name from the arg list.
 * @return 1 on success, 0 otherwise.
 */
int SAPParseArguments(void* dest, int argc, char** argv);

/**
 * Sets the callback function to be called for each argument.
 * @param callback The callback function to be called.
 */
void SAPSetCallback(parse_callback_t callback);

/**
 * Gets the next token from the argv list provided.
 * @return A pointer to the next arg if present. `NULL` otherwise.
 */
const char* SAPGetNextToken(void);

/**
 * Set's the internal error message variable which can later be retrieved with `SAPGetErrorString()`.
 * @param err The type of error to set.
 */
void SAPSetError(sap_err_t err);

/**
 * Set's the internal error message variable to the provided message which can later be retrieved with `SAPGetErrorString()`.
 * @param msg The message to set the error to.
 */
void SAPSetErrorString(const char* msg);

/**
 * Returns the current error from the parser.
 */
const char* SAPGetErrorString(void);