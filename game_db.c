// game_db.c
//
// Course project for CS361. Implements a SQLite database for retro game
// collecting with a CLI. Focused on Nintendo 64 games.
//
// Author: Taylor Cole

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

#include <sqlite3.h>
#include <curl/curl.h>

#include "cJSON.h"
#include "libbase64.h"

// reference for sqlite wrapper function --------------------------------------
// int sqlite3_exec(
//   sqlite3*,                                  /* An open database */
//   const char *sql,                           /* SQL to be evaluated */
//   int (*callback)(void*,int,char**,char**),  /* Callback function */
//   void *,                                    /* 1st argument to callback */
//   char **errmsg                              /* Error msg written here */
// );

// Defines, structs -----------------------------------------------------------

// Terminal escape sequences to color text Red, Green or Blue, or turn off
#define     R_ON     "\x1b[31m"
#define     G_ON     "\x1b[32m"
#define     Y_ON     "\x1b[33m"
#define     B_ON     "\x1b[34m"
#define     M_ON     "\x1b[35m"

#define     C_OFF    "\x1b[0m"


// Strings that can grow D_ynamically
typedef struct D_String {
    size_t size;
    size_t capacity;
    char *data;
} D_String;

// Stores an array of strings as a Row from an SQL query
typedef struct Row {
    size_t size;
    size_t capacity;
    D_String **data;
} Row;

// Stores an array of Rows as a Table from an SQL query
typedef struct Table {
    size_t size;
    size_t capacity;
    Row **data;
} Table;

// Declarations ---------------------------------------------------------------

// Boilerplate for working with dynamic strings, tables, etc.
D_String *d_str_init(const char *s);
void d_str_free(D_String *str_arr);
void d_str_resize(D_String *str_arr, size_t new_capacity);
void d_str_append(D_String *str_arr, const char *s);
void d_str_prepend(const char *s, D_String *str_arr);

Row *row_init(void);
void row_free(Row *r);
void row_resize(Row *r, size_t new_capacity);
void row_append_field(Row *r, D_String *field);
D_String **row_get_field_arr(Row *r);
D_String *row_get_field(Row *r, size_t x);
char *row_get_field_str(Row *r, size_t x);

Table *table_init(void);
void table_free(Table *t);
void table_resize(Table *t, size_t new_capacity);
void table_append_row(Table *t, Row *r);
Row *table_get_row(Table *t, size_t x);
D_String **table_get_field_arr(Table *t, size_t x);
D_String *table_get_field(Table *t, size_t x, size_t y);
char *table_get_field_str(Table *t, size_t x, size_t y);

// Helper functions
void die_db(const char *msg, sqlite3 *db);
D_String *read_file_to_buf(const char* filename);
char get_input_char(const char *valid_chars);
int get_input_str(char *input_buf, int buf_size);
int row_find_max_len(Row *r);
void print_bar(int length);
void get_checkbox_vals(Row *game_info, char *checkbox);
void print_game_table(Table *game_table, const char option, int img_width);
Table *select_to_table(sqlite3 *db, const char* command);

// sqlite3 callback functions
int get_select_result(void *table, int col_count, char **strings_obtained, char **col_names);
int get_select_json_arr(void *json_arr, int col_count, char **strings_obtained, char **col_names);

// Database CRUD actions
void reset_database(sqlite3 *db);
void add_to_collection(sqlite3 *db, Row *game_row);
void display_collection(sqlite3 *db);
void update_from_collection(sqlite3 *db, Row *game);
void delete_from_collection(sqlite3 *db, Row *game);

// Menus
void menu_browse_collection(sqlite3 *db);
void menu_add_game(sqlite3 *db);
void menu_update_game(sqlite3 *db);
void menu_delete_game(sqlite3 *db);

// Libcurl / JSON things to interact with microservices
int test_health(const char *url);
int check_all_services(void);
size_t bytes_only(void *buffer, size_t size, size_t nmemb, void *userp);
size_t write_cb(char *contents, size_t size, size_t nmemb, void *userp);
void collection_to_json_arr(sqlite3 *db, D_String *json_arr);
void game_data_to_json_arr(sqlite3 *db, D_String *json_arr);
D_String *post_req_service(const char *url, D_String *json);

// Filter service
D_String *get_filter_json(sqlite3 *db, const char *table_name, const char *value, const char *op, const char *field);
void filter_and_print(sqlite3 *db, const char *table_name, const char *value, const char *op, const char *field);

// Image service
int upload_img_to_service(const char *url, const char *img_file);
int upload_all_images(sqlite3 *db);
D_String *get_img_by_id(const char *game_id);
int viu_display_image(char *img_id, int width);

// random string service
D_String *get_random_msg(const char *group);

// Statistics service
void display_statistics(sqlite3 *db);

// Trivia game
void trivia_game(sqlite3 *db);


int main(void)
{
    sqlite3 *db;
    int rc;
    char option = '0';

    // Check the health of the microservices (make sure they are on)
    rc = check_all_services();
    if (rc) return 1;

    printf(
        G_ON // set terminal to green
        "⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⢿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⡟⠉⠁⠀⠀⣈⣩⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⡿⠿⠛⠛⠛⠿⣿⠟⠀⠀⠀⣠⣿⣿⣿⣿⣿⣿⠿⠛⠋⠛⠻⠿⣿⣿⣿\n"
        "⣿⣿⣿⡇⠀⠀⠀⣤⣶⣾⡆⠀⠀⣰⣿⣿⣿⣿⡿⠋⠀⠀⠀⢀⣤⣶⣿⣿⣿⣿\n"
        "⣿⣿⣿⡇⠀⠀⠀⠘⣿⣿⣿⡄⠈⠉⠀⠀⠈⢉⣀⠀⠀⠀⠀⢸⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⡇⠀⠀⠀⠀⠘⣿⣿⡇⠀⠀⠀⣴⣾⣿⣿⣷⡀⠀⠀⢸⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⡇⠀⠀⠀⠀⠀⠘⣿⡇⠀⠀⠀⣿⣿⣿⣿⣿⣿⣆⠀⢸⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⡇⠀⠀⢰⡄⠀⠀⠘⡇⠀⠀⠀⣿⣿⣿⡟⢿⣿⣿⣷⣸⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⡇⠀⠀⢸⣿⡄⠀⠀⠀⠀⠀⠀⣿⣿⣿⡇⠀⠻⣿⣿⣿⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⡇⠀⠀⢸⣿⣿⣆⠀⠀⠀⠀⠀⣿⣿⣿⣷⣄⠀⠈⢿⣿⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⣿⣷⣦⣼⣿⣿⣿⣆⠀⠀⠀⠀⣿⣿⣿⣿⣿⣿⣶⣦⣽⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣦⣀⠀⠀⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣶⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿\n"
        "⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿\n\n"
        "███  ██ ▄██▀▀▀ ██  ██   ████▄   ▄▄▄ ▄▄▄▄▄▄ ▄▄▄  ▄▄▄▄   ▄▄▄   ▄▄▄▄ ▄▄▄▄▄\n"
        "██ ▀▄██ ██▄▄▄  ▀█████   ██  ██ ██▀██  ██  ██▀██ ██▄██ ██▀██ ███▄▄ ██▄▄\n"
        "██   ██ ▀█▄▄█▀     ██   ████▀  ██▀██  ██  ██▀██ ██▄█▀ ██▀██ ▄▄██▀ ██▄▄▄\n\n"
        C_OFF // set terminal to normal color

        "Welcome! The program lets you keep track of your Nintendo 64 game collection\n"
        "via an interactive command-line interface. The database is preloaded with\n"
        "basic information on all N64 games. You can record which games are in your\n"
        "collection, including specific condition details like whether it is in the\n"
        "box, has the manual, or is sealed.\n\n"

        "Requires a terminal emulator and comfortability with typing commands.\n"
        "Interface is designed to be as simple as possible to reduce cognitive load\n"
        "and make the software easy to engage with using only the keyboard.\n\n"

        "Interact with the database via the given options.\n\n");

    rc = sqlite3_open("./n64_database.db", &db);
    if (rc) die_db("Couldn't open database", db);

    D_String *msg = get_random_msg("facts");
    printf(Y_ON"Random Fact: %s\n\n"C_OFF, msg->data);
    d_str_free(msg);

    // Main Menu
    while (option != '6') {
        printf(G_ON
               "|---------------------------------------|\n"
               "|               Main Menu               |\n"
               "|---------------------------------------|\n"
               "|"C_OFF"Choose an option:"G_ON"                      |\n"
               "|"B_ON"(1) "C_OFF"Browse or Interact with collection"G_ON" |\n"
               "|"B_ON"(2) "C_OFF"Add a game to the collection"G_ON"       |\n"
               "|"B_ON"(3) "C_OFF"Update a game in the collection"G_ON"    |\n"
               "|"B_ON"(4) "C_OFF"Delete a game from your collection"G_ON" |\n"
               "|"B_ON"(5) "C_OFF"Create or reset the database"G_ON"       |\n"
               "|"B_ON"(6) "C_OFF"Exit program"G_ON"                       |\n"
               "|---------------------------------------|\n"
               C_OFF);

        option = get_input_char("123456");

        switch(option) {
        case '1':
            menu_browse_collection(db);
            break;
        case '2':
            menu_add_game(db);
            break;
        case '3':
            menu_update_game(db);
            break;
        case '4':
            menu_delete_game(db);
            break;
        case '5':
            reset_database(db);
            break;
        case '6':
            msg = get_random_msg("goodbye");
            printf(M_ON"%s\n\n"C_OFF, msg->data);
            d_str_free(msg);
            break;
        default:
            die_db("problem with get_input_char", db);
            break;
        }
    }
    sqlite3_close(db);
    return 0;
}

// Helper functions, mass of boilerplate --------------------------------------

/**
 * Helper function for error handling. Closes database before exiting.
 */
void die_db(const char *msg, sqlite3 *db)
{
    perror(msg);
    printf("db_err: %s\n", sqlite3_errmsg(db));
    sqlite3_close(db);
    exit(1);
}

/**
 * Initialize dynamic string array with a given string or as empty if NULL
 * passed.
 */
D_String *d_str_init(const char *s)
{
    D_String *new_str = malloc(sizeof(D_String));

    if (s != NULL) {
        int len = strlen(s);
        new_str->size = len;
        new_str->capacity = len * 2;
        new_str->data = malloc(sizeof(*new_str->data) * new_str->capacity);
        memcpy(new_str->data, s, len + 1);
    } else {
        new_str->size = 0;
        new_str->capacity = 4;
        new_str->data = malloc(sizeof(*new_str->data) * new_str->capacity);
    }
    return new_str;
}

void d_str_free(D_String *str_arr)
{
    free(str_arr->data);
    free(str_arr);
}

/**
 * Resize the dynamic array to the given capacity
 */
void d_str_resize(D_String *str_arr, size_t new_capacity)
{
    if (new_capacity > str_arr->size) {
        str_arr->data = realloc(str_arr->data, new_capacity * sizeof(*str_arr->data));
        str_arr->capacity = new_capacity;
    }
}

/**
 * Appends a string to the end of the array
 */
void d_str_append(D_String *str_arr, const char *s)
{
    int s_len = strlen(s);

    if (str_arr->size + s_len + 1 >= str_arr->capacity)
        d_str_resize(str_arr, (str_arr->size + s_len + 1) * 2);

    memcpy(&str_arr->data[str_arr->size], s, s_len + 1);
    str_arr->size += s_len;
}

/**
 * Prepends a string to the beginning of the array
 */
void d_str_prepend(const char *s, D_String *str_arr)
{
    int s_len = strlen(s);

    if (str_arr->size + s_len >= str_arr->capacity)
        d_str_resize(str_arr, (str_arr->size + s_len) * 2);

    memmove(&str_arr->data[s_len], str_arr->data, str_arr->size + 1);

    memcpy(str_arr->data, s, s_len);
    str_arr->size += s_len;
}

Row *row_init(void)
{
    Row *r = malloc(sizeof(Row));
    r->size = 0;
    r->capacity = 4;
    r->data = malloc(sizeof(*r->data) * r->capacity);
    return r;
}

void row_free(Row *r)
{
    for (size_t i = 0; i < r->size; i++)
        d_str_free(r->data[i]);

    free(r->data);
    free(r);
}

void row_resize(Row *r, size_t new_capacity)
{
    if (new_capacity > r->size) {
        r->data = realloc(r->data, new_capacity * sizeof(*r->data));
        r->capacity = new_capacity;
    }
}

void row_append_field(Row *r, D_String *field)
{
    if (r->size == r->capacity)
        row_resize(r, r->capacity * 2);

    r->data[r->size++] = field;
}

inline D_String **row_get_field_arr(Row *r)
{
    return r->data;
}

inline D_String *row_get_field(Row *r, size_t x)
{
    return r->data[x];
}

inline char *row_get_field_str(Row *r, size_t x)
{
    return r->data[x]->data;
}

Table *table_init(void)
{
    Table *t = malloc(sizeof(Table));
    t->size = 0;
    t->capacity = 4;
    t->data = malloc(sizeof(*t->data) * t->capacity);
    return t;
}

void table_free(Table *t)
{
    for (size_t i = 0; i < t->size; i++)
        row_free(t->data[i]);

    free(t->data);
    free(t);
}

void table_resize(Table *t, size_t new_capacity)
{
    if (new_capacity > t->size) {
        t->data = realloc(t->data, new_capacity * sizeof(*t->data));
        t->capacity = new_capacity;
    }
}

void table_append_row(Table *t, Row *r)
{
    if (t->size == t->capacity)
        table_resize(t, t->capacity * 2);

    t->data[t->size++] = r;
}

inline Row *table_get_row(Table *t, size_t x)
{
    return t->data[x];
}

inline D_String **table_get_field_arr(Table *t, size_t x)
{
    return t->data[x]->data;
}

inline D_String *table_get_field(Table *t, size_t x, size_t y)
{
    return t->data[x]->data[y];
}

inline char *table_get_field_str(Table *t, size_t x, size_t y)
{
    return t->data[x]->data[y]->data;
}

/**
 * Reads entire file to a D_String
 */
D_String *read_file_to_buf(const char* filename)
{
    char line[256];
    D_String *contents = d_str_init(NULL);

    FILE *fp = fopen(filename, "r");
    if (!fp) return NULL;

    while (fgets(line, sizeof(line), fp) != NULL)
        d_str_append(contents, line);

    fclose(fp);
    return contents;
}

/**
 * Gets user input and returns the first char as the chosen option.
 */
char get_input_char(const char *valid_chars)
{
    char input_buf[256];
    char option;

    while (1) {
        printf("> ");
        fflush(stdout);

        if (fgets(input_buf, sizeof(input_buf), stdin) == NULL) {
            printf("\nBad input! Try again.\n\n");
            continue;
        }
        sscanf(input_buf, "%c", &option);
        printf("\n");

        if (valid_chars != NULL) {
            int len = strlen(valid_chars);
            for (int i = 0; i < len; i++) {
                if (option == valid_chars[i])
                    return option;
            }
            printf("Bad input! Try again\n\n");
            continue;
        }
        return option;
    }
}

/**
 * Helper function to read a string from user input into the given
 * parameter. Strips the newline at the end.
 */
int get_input_str(char *input_buf, int buf_size)
{
    printf("> ");
    if (fgets(input_buf, buf_size, stdin) == NULL)
        return 1;

    printf("\n");

    //Strip the newline
    input_buf[strlen(input_buf) - 1] = '\0';
    return 0;
}

/**
 * Finds the maximum length among the fields of a row.
 */
int row_find_max_len(Row *r)
{
    size_t max_len = 0;
    for (size_t i = 0; i < r->size; i++) {
        if (r->data[i]->size > max_len)
            max_len = r->data[i]->size;
    }
    return (int)max_len;
}

/**
 * Prints a '|---|' of a given length
 */
void print_bar(int length)
{
    printf(G_ON"|");
    for (int i = 0; i < length; i++)
        printf("-");
    printf("|"C_OFF"\n");
}

/**
 * Helper function to get checkbox values as array of chars to print. Stored
 * in indexes 8, 9, 10, 11 of row.
 */
void get_checkbox_vals(Row *game_info, char *checkbox)
{
    for (size_t i = 8; i < 12; i++) {
        char *val = row_get_field_str(game_info, i);
        if (val[0] == '1')
            checkbox[i-8] = 'X';
        else
            checkbox[i-8] = ' ';
    }
}

/**
 * Print game info for games in collection. Asks user if they want to display
 * it all or just a list of titles.
 * TODO: Use image service to display the box art.
 */
void print_game_table(Table *game_table, const char option, int img_width)
{
    // Titles only
    if (option == '2') {
        print_bar(57);
        for (size_t i = 0; i < game_table->size; i++) {
            Row *game_info = table_get_row(game_table, i);
            char checkbox[4];
            get_checkbox_vals(game_info, checkbox);
            printf(G_ON
                   "  Title:"C_OFF" %s"G_ON"\n"
                   "  Condition:"C_OFF" cart "R_ON"[%c]"C_OFF", boxed "R_ON"[%c]"C_OFF
                   ", manual "R_ON"[%c]"C_OFF", sealed "R_ON"[%c]"C_OFF"  "G_ON"\n",
                   row_get_field_str(game_info, 2),
                   checkbox[0], checkbox[1], checkbox[2], checkbox[3]);
            print_bar(57);
        }
        return;
    }
    // Game info only, for games not in collection
    if (option == '3') {
        Row *game_info = table_get_row(game_table, 0);
        print_bar(57);

        viu_display_image(row_get_field_str(game_info, 0), img_width);

        printf(G_ON
               "  Title: "C_OFF"%s"G_ON"\n"
               "  Release Year: "C_OFF"%s"G_ON"\n"
               "  Developer: "C_OFF"%s"G_ON"\n"
               "  Publisher: "C_OFF"%s"G_ON"\n"
               "  Genre: "C_OFF"%s"G_ON"\n"
               "  Score: "C_OFF"%s"G_ON"\n"
               C_OFF,
               row_get_field_str(game_info, 2), row_get_field_str(game_info, 3),
               row_get_field_str(game_info, 4), row_get_field_str(game_info, 5),
               row_get_field_str(game_info, 6), row_get_field_str(game_info, 7));
        print_bar(57);
        return;
    }
    // Everything for a collection item
    print_bar(57);
    for (size_t i = 0; i < game_table->size; i++) {
        Row *game_info = table_get_row(game_table, i);
        char checkbox[4];
        get_checkbox_vals(game_info, checkbox);

        // Print the boxart to the terminal using viu
        viu_display_image(row_get_field_str(game_info, 0), img_width);

        printf(G_ON
               "  Title:"C_OFF" %s"G_ON"\n"
               "  Release Date:"C_OFF" %s"G_ON"\n"
               "  Developer:"C_OFF" %s"G_ON"\n"
               "  Publisher:"C_OFF" %s"G_ON"\n"
               "  Genre:"C_OFF" %s"G_ON"\n"
               "  Score:"C_OFF" %s"G_ON"\n"
               "  Condition:"C_OFF" cart "R_ON"[%c]"C_OFF", boxed "R_ON"[%c]"C_OFF
                            ", manual "R_ON"[%c]"C_OFF", sealed "R_ON"[%c]"C_OFF"  "G_ON"\n"
               C_OFF,
               row_get_field_str(game_info, 2), row_get_field_str(game_info, 3),
               row_get_field_str(game_info, 4), row_get_field_str(game_info, 5),
               row_get_field_str(game_info, 6), row_get_field_str(game_info, 7),
               checkbox[0], checkbox[1], checkbox[2], checkbox[3]);
        print_bar(57);
    }
}

/**
 * Helper function to load SQLite command result to a table
 */
Table *select_to_table(sqlite3 *db, const char* command)
{
    Table *t = table_init();

    int rc = sqlite3_exec(db, command, get_select_result, t, NULL);
    if (rc) die_db("sqlite3_exec in select_to_table", db);

    return t;
}

/**
 * Loads game info as the JOIN of game_data and collection tables to
 * memory. Searches by title.
 */
Table *game_to_table(sqlite3 *db, const char *title)
{
    char command[512];
    snprintf(command, sizeof(command),
             "SELECT collection.game_id, collection.collection_id, "
                    "game_data.title, game_data.release_date, "
                    "game_data.developer, game_data.publisher, "
                    "game_data.genre, game_data.score, "
                    "collection.cart, collection.boxed, "
                    "collection.manual, collection.sealed "
             "FROM game_data JOIN collection "
             "ON collection.game_id = game_data.game_id "
             "WHERE game_data.title=\"%s\";", title);

     return select_to_table(db, command);
}

// sqlite3 callback functions -------------------------------------------------
// Format: int (*callback)(void *, int, char **, char **)

/**
 * Callback function to load result of SQL query to a Table
 */
int get_select_result(void *table, int col_count, char **strings_obtained, char **col_names)
{
    Table *t = (Table *)table;
    Row *select_row = row_init();
    D_String *field = NULL;

    for (int i = 0; i < col_count; i++) {
        field = d_str_init(NULL);
        if (strings_obtained[i] != NULL)
            d_str_append(field, strings_obtained[i]);

        row_append_field(select_row, field);
    }
    table_append_row(t, select_row);
    return 0;
}

/**
 * Callback to load result of SQL query as a JSON array
 */
int get_select_json_arr(void *d_str_arr, int col_count, char **strings_obtained, char **col_names)
{
    D_String *json_arr = (D_String *)d_str_arr;
    d_str_append(json_arr, strings_obtained[0]);

    return 0;
}


// Database CRUD functionality ------------------------------------------------

/**
 * Either creates or resets the database by running the DDL file.
 */
void reset_database(sqlite3 *db)
{
    printf("Are you sure you want to reset the database? "
           "Collection data will be lost.\n(y/n)");

    int option = get_input_char("yn");

    if (option == 'y') {
        D_String *command = read_file_to_buf("./n64_ddl.sql");
        if (!command) die_db("Error loading file in reset_database", db);

        int rc = sqlite3_exec(db, command->data, NULL, NULL, NULL);
        if (rc) die_db("sqlite3_exec in reset_database", db);

        d_str_free(command);
        printf("Database reset!!\n\n");
        // Upload all image files to microservice
        //int rc = upload_all_images(db);
        //if (rc) die_db("Failed to upload images in reset_database", db);
    } else {
        printf("Backtracking, no reset\n\n");
    }
}

/**
 * Create: Add a game to the collection
 */
void add_to_collection(sqlite3 *db, Row *game_row)
{
    char *game_id = row_get_field_str(game_row, 0);
    printf("Adding game: \"%s\" (ID: %s)\n\nEnter collection details:\n\n",
           row_get_field_str(game_row, 2), game_id);

    int c_info[4] = {0, 0, 0, 0};

    printf("Do you have the cart?\n(y/n) ");
    char option = get_input_char("yn");
    if (option == 'y') c_info[0] = 1;

    printf("Is it in the box?\n(y/n) ");
    option = get_input_char("yn");
    if (option == 'y') c_info[1] = 1;

    printf("Do you have the manual?\n(y/n) ");
    option = get_input_char("yn");
    if (option == 'y') c_info[2] = 1;

    printf("Is it sealed?\n(y/n) ");
    option = get_input_char("yn");
    if (option == 'y') c_info[3] = 1;

    char command[128];
    snprintf(command, sizeof(command),
             "INSERT INTO collection (game_id, cart, boxed, manual, sealed) "
             "VALUES (%s, %d, %d, %d, %d);",
             game_id, c_info[0], c_info[1], c_info[2], c_info[3]);

    int rc = sqlite3_exec(db, command, NULL, NULL, NULL);
    if (rc) die_db("sqlite3_exec in add_to_collection", db);

    printf("Successfully added the game to your collection!\n\n");
}

/**
 * Read: Print all games in current collection
 */
void display_collection(sqlite3 *db)
{
    char *command = "SELECT game_data.game_id, collection.collection_id,"
                           "game_data.title, game_data.release_date, "
                           "game_data.developer, game_data.publisher, "
                           "game_data.genre, game_data.score, "
                           "collection.cart, collection.boxed, "
                           "collection.manual, collection.sealed "
                    "FROM game_data JOIN collection "
                    "ON collection.game_id = game_data.game_id";

    Table *collection = select_to_table(db, command);

    printf("Would you like to see all information or just a list of titles?\n\n"
           G_ON
           "|---------------------------------------|\n"
           "|"C_OFF"Choose an option:"G_ON"                      |\n"
           "|"B_ON"(1) "C_OFF"Display all game information"G_ON"       |\n"
           "|"B_ON"(2) "C_OFF"Display a list of titles only"G_ON"      |\n"
           "|---------------------------------------|\n"
           C_OFF);

    char option = get_input_char("12");

    if (collection->size == 0)
        printf("It looks like your collection is empty!");
    else
        print_game_table(collection, option, 15);

    printf("\n");
    table_free(collection);
}

/**
 * Searches collection table for a specific game by title and displays the
 * result if found.
 */
Table *search_collection(sqlite3 *db, const char* prompt)
{
    char input_buf[128];
    Table *game_from_collection = NULL;

    while (1) {
        printf("%s", prompt);
        if (get_input_str(input_buf, sizeof(input_buf)))
            die_db("search_collection error getting user input", db);

        printf("\nYou entered: \"%s\". Checking if exists in collection...\n\n", input_buf);

        game_from_collection = game_to_table(db, input_buf);

        if (game_from_collection->size == 0) {
            table_free(game_from_collection);
            printf("Looks like you don't have that game in your collection!\n"
                   "Here are the closest matches:\n\n");

            filter_and_print(db, "collection", input_buf, "in", "title");

            printf("\nTry again?\n(y/n) ");

            char option = get_input_char("yn");
            if (option != 'y')
                return NULL;

            continue;
        }
        return game_from_collection;
    }
}

/**
 * Update: Change the collection details for a game in your collection
 */
void update_from_collection(sqlite3 *db, Row *game)
{
    char *collection_id = row_get_field_str(game, 1);

    printf("Updating game \"%s\" (ID: %s)...\n",
           row_get_field_str(game, 2), row_get_field_str(game, 0));

    int c_info[4] = {
        row_get_field_str(game, 8)[0] - 48,
        row_get_field_str(game, 9)[0] - 48,
        row_get_field_str(game, 10)[0] - 48,
        row_get_field_str(game, 11)[0] - 48
    };

    char *y = "Yes "R_ON"[X]"C_OFF;
    char *n = "No "R_ON"[ ]"C_OFF;
    char *haves[4];
    for (int i = 0; i < 4; i++)
        haves[i] = (c_info[i] == 1) ? y : n;

    printf("Do you have the cart? (Currently: %s)\n(y/n) ", haves[0]);
    char option = get_input_char("yn");
    if (option == 'y')
        c_info[0] = 1;
    else
        c_info[0] = 0;

    printf("Is it in the box? (Currently: %s)\n(y/n) ", haves[1]);
    option = get_input_char("yn");
    if (option == 'y')
        c_info[1] = 1;
    else
        c_info[1] = 0;

    printf("Do you have the manual? (Currently: %s)\n(y/n) ", haves[2]);
    option = get_input_char("yn");
    if (option == 'y')
        c_info[2] = 1;
    else
        c_info[2] = 0;

    printf("Is it sealed? (Currently: %s)\n(y/n) ", haves[3]);
    option = get_input_char("yn");
    if (option == 'y')
        c_info[3] = 1;
    else
        c_info[3] = 0;

    char command[128];
    snprintf(command, sizeof(command),
             "UPDATE collection "
             "SET cart=%d, boxed=%d, manual=%d, sealed=%d "
             "WHERE collection_id=%s;",
             c_info[0], c_info[1], c_info[2], c_info[3], collection_id);

    int rc = sqlite3_exec(db, command, NULL, NULL, NULL);
    if (rc) die_db("sqlite3_exec in update_from_collection", db);

    printf("Successfully updated the game to your collection!\n\n");
}

/**
 * Delete: Remove a game from your collection
 */
void delete_from_collection(sqlite3 *db, Row *game)
{
    printf("Deleting game \"%s\" (ID: %s)...\n",
           row_get_field_str(game, 2), row_get_field_str(game, 0));

    char command[128];
    snprintf(command, sizeof(command),
             "DELETE FROM collection WHERE collection_id=%s;",
             row_get_field_str(game, 1));

    int rc = sqlite3_exec(db, command, NULL, NULL, NULL);
    if (rc) die_db("delete_from_collection failed to run command", db);

    printf("Done!\n\n");
}

// Menus for CLI --------------------------------------------------------------

/**
 * Sub-menu for actions to browse collection
 */
void menu_browse_collection(sqlite3 *db)
{
    char option = '0';
    while (option != '5') {
        printf(G_ON
               "|-----------------------------------------|\n"
               "|        Interact with Collection         |\n"
               "|-----------------------------------------|\n"
               "|"C_OFF"Choose an option:"G_ON"                        |\n"
               "|"B_ON"(1) "C_OFF"Display all games in collection"G_ON"      |\n"
               "|"B_ON"(2) "C_OFF"Search for a game by name"G_ON"            |\n"
               "|"B_ON"(3) "C_OFF"Review statistics on collection"G_ON"      |\n"
               "|"B_ON"(4) "C_OFF"Answer a trivia question for a game"G_ON"  |\n"
               "|"B_ON"(5) "C_OFF"Back to main menu"G_ON"                    |\n"
               "|-----------------------------------------|\n"
               C_OFF);

        option = get_input_char("12345");
        switch(option) {
        case '1':
            display_collection(db);
            break;
        case '2':
            Table *game = search_collection(db, "Enter title of game:\n");
            if (game != NULL) {
                print_game_table(game, '1', 24);
                table_free(game);
            }
            break;
        case '3':
            display_statistics(db);
            break;
        case '4':
            trivia_game(db);
            break;
        }
        }
    printf("\nBack to main menu...\n\n");
}

/**
 * Sub-menu to add a game to the collection.
 */
void menu_add_game(sqlite3 *db)
{
    char input_buf[128];
    Table *game_data_result = NULL;

    // Repeats based on user input
    while (1) {
        printf("Enter title of game to add:\n");
        if (get_input_str(input_buf, sizeof(input_buf)))
            die_db("menu_add_game error getting user input", db);

        printf("\n\nYou entered: \"%s\". Checking if it exists in game_data...\n", input_buf);

        char command[384 + sizeof(input_buf)];
        snprintf(command, sizeof(command),
                 "SELECT game_data.game_id, collection.game_id, "
                        "game_data.title, game_data.release_date, "
                        "game_data.developer, game_data.publisher, "
                        "game_data.genre, game_data.score "
                 "FROM game_data LEFT JOIN collection "
                 "ON game_data.game_id=collection.game_id "
                 "WHERE game_data.title=\"%s\";", input_buf);

        game_data_result = select_to_table(db, command);

        if (game_data_result->size == 0) {
            table_free(game_data_result);
            printf("Looks like the database doesn't have that game!\n"
                   "Here are the closest matches:\n\n");

            filter_and_print(db, "game_data", input_buf, "in", "title");

            printf("\nTry again?\n(y/n) ");

            char option = get_input_char("yn");
            if (option != 'y') {
                printf("Back to main menu...\n");
                return;
            }
            continue;
        }

        // Found a game, checking if collection ID is null (not in collection)
        D_String *collection_id = table_get_field(game_data_result, 0, 1);
        if (collection_id->size != 0) {
            table_free(game_data_result);
            printf("Looks like you already have that game in your collection!\n\n"
                   "Try again?\n(y/n) ");

            char option = get_input_char("yn");
            if (option != 'y') {
                printf("Back to main menu...\n");
                return;
            }
            continue;
        }
        break;
    }
    printf("Game found! Here's the info:\n\n");

    print_game_table(game_data_result, '3', 24);

    printf("\nAdd to collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        add_to_collection(db, table_get_row(game_data_result, 0));
    else
        printf("Back to main menu...\n\n");

    table_free(game_data_result);
}

/**
 * Sub-menu to update the collection details in the collection
 */
void menu_update_game(sqlite3 *db)
{
    char *prompt = "Enter title of game to update:\n";
    Table *game_from_collection = search_collection(db, prompt);
    if (game_from_collection == NULL) {
        printf("Back to main menu...\n");
        return;
    }

    printf("Game found! Here's the info:\n");
    print_game_table(game_from_collection, '1', 24);

    printf("Are you sure you want to update this game in your collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        update_from_collection(db, table_get_row(game_from_collection, 0));
    else
        printf("Back to main menu...\n\n");

    table_free(game_from_collection);
}

/**
 * Sub-menu for finding and deleting a game from the collection
 */
void menu_delete_game(sqlite3 *db)
{
    char *prompt = "Enter title of game to delete:\n";
    Table *game_from_collection = search_collection(db, prompt);
    if (game_from_collection == NULL) {
        printf("Back to main menu...\n");
        return;
    }

    printf("Game found! Here's the info:\n");
    print_game_table(game_from_collection, '1', 24);

    printf("Are you sure you want to delete this from your collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        delete_from_collection(db, table_get_row(game_from_collection, 0));
    else
        printf("Back to main menu...\n\n");

    table_free(game_from_collection);
}


// Libcurl / JSON functions to interact with microservices --------------------

/**
 * Callback function used to stop libcurl command from printing to stdout and
 * only return the bytes received.
 */
size_t bytes_only(void *buffer, size_t size, size_t nmemb, void *userp)
{
   return size * nmemb;
}

/**
 * Makes sure all the microservices are working by sending a request to check
 * the health of the program.
 *
 * Basic equivalent to "curl URL" on commandline
 */
int test_health(const char *url)
{
  CURLcode ret;
  CURL *hnd;

  hnd = curl_easy_init();
  curl_easy_setopt(hnd, CURLOPT_BUFFERSIZE, 102400L);
  curl_easy_setopt(hnd, CURLOPT_URL, url);
  curl_easy_setopt(hnd, CURLOPT_NOPROGRESS, 1L);
  curl_easy_setopt(hnd, CURLOPT_USERAGENT, "curl/8.5.0");
  curl_easy_setopt(hnd, CURLOPT_MAXREDIRS, 50L);
  curl_easy_setopt(hnd, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_2TLS);
  curl_easy_setopt(hnd, CURLOPT_FTP_SKIP_PASV_IP, 1L);
  curl_easy_setopt(hnd, CURLOPT_TCP_KEEPALIVE, 1L);

  // Don't write to stdout
  curl_easy_setopt(hnd, CURLOPT_WRITEFUNCTION, bytes_only);

  ret = curl_easy_perform(hnd);

  curl_easy_cleanup(hnd);
  hnd = NULL;

  return (int)ret;
}

/**
 * Helper function to test the health of all services required by the main
 * program.
 */
int check_all_services(void)
{
    // Image service
    int rc = test_health("127.0.0.1:5002/health");
    if (rc) {
        fprintf(stderr, "Image Service is not running\n");
        return 1;
    }
    return 0;
}

/**
 * Appends all the game collection info to a string as a JSON array.
 */
void collection_to_json_arr(sqlite3 *db, D_String *json_arr)
{
    char *command =
        "SELECT json_group_array( "
                    "json_object( "
                    "'game_id', game_data.game_id,"
                    "'title', game_data.title,"
                    "'release_date', game_data.release_date,"
                    "'developer', game_data.developer,"
                    "'publisher', game_data.publisher,"
                    "'genre', game_data.genre,"
                    "'score', game_data.score,"
                    "'collection_id', collection.collection_id,"
                    "'cart', collection.cart,"
                    "'boxed', collection.boxed,"
                    "'manual', collection.manual,"
                    "'sealed', collection.sealed"
                    ")"
                ")"
        "FROM game_data JOIN collection "
        "ON game_data.game_id=collection.game_id;";

    int rc = sqlite3_exec(db, command, get_select_json_arr, json_arr, NULL);
    if (rc) die_db("sqlite3_exec in collection_to_json_arr", db);
}

/**
 * Appends all the game data info to a string as a JSON array.
 */
void game_data_to_json_arr(sqlite3 *db, D_String *json_arr)
{
    char *command =
        "SELECT json_group_array( "
                    "json_object( "
                    "'game_id', game_data.game_id,"
                    "'title', game_data.title,"
                    "'release_date', game_data.release_date,"
                    "'developer', game_data.developer,"
                    "'publisher', game_data.publisher,"
                    "'genre', game_data.genre,"
                    "'score', game_data.score"
                    ")"
                ")"
        "FROM game_data;";

    int rc = sqlite3_exec(db, command, get_select_json_arr, json_arr, NULL);
    if (rc) die_db("sqlite3_exec in collection_to_json_arr", db);
}

/**
 * Callback function to load curl data into a chunk of memory.
 *
 * learned from: https://curl.se/libcurl/c/getinmemory.html
 */
size_t write_cb(char *contents, size_t size, size_t nmemb, void *userp)
{
    size_t realsize = size * nmemb;
    D_String *mem = (D_String *)userp;

    char *ptr = realloc(mem->data, mem->size + realsize + 1);
    if (!ptr) return 0;

    mem->data = ptr;
    memcpy(&mem->data[mem->size], contents, realsize);
    mem->size += realsize;
    mem->capacity += realsize;
    mem->data[mem->size] = 0;

    return realsize;
}

/**
 * Calls the microservice via libcurl POST request and gets the JSON response.
 * Sends JSON in the POST request.
 */
D_String *post_req_service(const char *url, D_String *json)
{
    D_String *chunk = malloc(sizeof(D_String));
    chunk->data = malloc(1);
    chunk->size = 0;

    CURLcode result = curl_global_init(CURL_GLOBAL_ALL);
    if (result != CURLE_OK) return NULL;

    CURL *curl = curl_easy_init();
    if (curl) {
        CURLcode res;

        // specify URL
        curl_easy_setopt(curl, CURLOPT_URL, url);

        // specify POST data
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json->data);

        // Set content type
        struct curl_slist *headers = NULL;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

        // Send data to callback function
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);

        // Pass chunk to callback
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)chunk);

        // Set user-agent field
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "libcurl-agent/1.0");

        // Get the data
        res = curl_easy_perform(curl);
        if (res != CURLE_OK) {
            fprintf(stderr, "Error: %s\n", curl_easy_strerror(res));
            d_str_free(chunk);
            return NULL;
        }
        curl_easy_cleanup(curl);
    }
    curl_global_cleanup();
    return chunk;
}

/**
 * Calls the microservice via libcurl GET request and gets the JSON response.
 */
D_String *get_req_service(const char *url)
{
    D_String *chunk = malloc(sizeof(D_String));
    chunk->data = malloc(1);
    chunk->size = 0;

    CURLcode result = curl_global_init(CURL_GLOBAL_ALL);
    if (result != CURLE_OK) return NULL;

    CURL *curl = curl_easy_init();
    if (curl) {
        CURLcode res;

        // specify URL
        curl_easy_setopt(curl, CURLOPT_URL, url);

        // Set content type
        struct curl_slist *headers = NULL;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

        // Send data to callback function
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);

        // Pass chunk to callback
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)chunk);

        // Set user-agent field
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "libcurl-agent/1.0");

        // Get the data
        res = curl_easy_perform(curl);
        if (res != CURLE_OK) {
            fprintf(stderr, "Error: %s\n", curl_easy_strerror(res));
            d_str_free(chunk);
            return NULL;
        }
        curl_easy_cleanup(curl);
    }
    curl_global_cleanup();
    return chunk;
}

// Filter service -------------------------------------------------------------

/**
 * Filters table field by keyword using the given operation. Creates JSON to
 * send to microservice
 */
D_String *get_filter_json(sqlite3 *db, const char *table_name, const char *value, const char *op, const char *field)
{
    char buf[128];
    snprintf(buf, sizeof(buf),
             "{\"condition\": { \"field\": \"%s\", \"operation\": \"%s\", "
                               "\"value\": \"%s\" }, "
             "\"records\": ", field, op, value);

    D_String *json = d_str_init(buf);

    if (!strncmp(table_name, "collection", strlen(table_name)))
        collection_to_json_arr(db, json);
    else if (!strncmp(table_name, "game_data", strlen(table_name)))
        game_data_to_json_arr(db, json);
    else
        die_db("error with table_name in get_filter_json", db);

    d_str_append(json, "}");
    return json;
}

/**
 * Searches a table for a title and then prints the closest matching result
 * by testing for string containment.
 */
void filter_and_print(sqlite3 *db, const char *table_name, const char *value, const char *op, const char *field)
{
    D_String *filter_json = get_filter_json(db, table_name, value, op, field);
    D_String *ret_json = post_req_service("127.0.0.1:5003/api/filter", filter_json);

    cJSON *json_obj = cJSON_Parse(ret_json->data);
    if (json_obj == NULL) die_db("error parsing json in filter_and_print", db);

    int arrsize = cJSON_GetArraySize(json_obj);
    if (arrsize != 0) {
        print_bar(57);
        cJSON *item = NULL;
        cJSON_ArrayForEach(item, json_obj) {
            if (cJSON_IsObject(item)) {
                cJSON *field_val = cJSON_GetObjectItem(item, field);
                if (cJSON_IsString(field_val) && (field_val->valuestring != NULL))
                    printf("  %s\n", field_val->valuestring);
            }
        }
        print_bar(57);
    } else {
        printf("(No matches found)\n");
    }
    cJSON_Delete(json_obj);
    d_str_free(filter_json);
    d_str_free(ret_json);
}

// Image microservice ---------------------------------------------------------

/**
 * Calls the image microservice via libcurl and uploads the image blob.
 * Adapted from output of --libcurl flag to curl command.
 *
 * Similar to command: curl -F "file=@{filepath}" URL
 */
int upload_img_to_service(const char *url, const char *img_file)
{
  CURLcode ret;
  CURL *hnd;
  curl_mime *mime1;
  curl_mimepart *part1;

  mime1 = NULL;

  hnd = curl_easy_init();
  curl_easy_setopt(hnd, CURLOPT_BUFFERSIZE, 102400L);
  curl_easy_setopt(hnd, CURLOPT_URL, url);
  curl_easy_setopt(hnd, CURLOPT_NOPROGRESS, 1L);
  mime1 = curl_mime_init(hnd);
  part1 = curl_mime_addpart(mime1);
  curl_mime_filedata(part1, img_file);
  curl_mime_name(part1, "file");
  curl_easy_setopt(hnd, CURLOPT_MIMEPOST, mime1);
  curl_easy_setopt(hnd, CURLOPT_USERAGENT, "curl/8.5.0");
  curl_easy_setopt(hnd, CURLOPT_MAXREDIRS, 50L);
  curl_easy_setopt(hnd, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_2TLS);
  curl_easy_setopt(hnd, CURLOPT_CUSTOMREQUEST, "POST");
  curl_easy_setopt(hnd, CURLOPT_FTP_SKIP_PASV_IP, 1L);
  curl_easy_setopt(hnd, CURLOPT_TCP_KEEPALIVE, 1L);

  ret = curl_easy_perform(hnd);

  curl_easy_cleanup(hnd);
  hnd = NULL;
  curl_mime_free(mime1);
  mime1 = NULL;

  return (int)ret;
}


/**
 * Helper function to upload all the images to the image service database that
 * correspond to the game_data table.
 */
int upload_all_images(sqlite3 *db)
{
    struct dirent *entry;
    DIR *dir = opendir("./boxart_by_id");
    if (dir == NULL) die_db("error reading directory", db);

    Row *img_files = row_init();

    while ((entry = readdir(dir)) != NULL) {
        if (*entry->d_name != '.')
            row_append_field(img_files, d_str_init(entry->d_name));
    }
    closedir(dir);

    for (int i = 0; i < img_files->size; i++) {
        D_String *filename = row_get_field(img_files, i);
        d_str_prepend("./boxart_by_id/", filename);

        int rc = upload_img_to_service("127.0.0.1:5002/api/images/upload", filename->data);
        if (rc) die_db("Error upload image", db);
    }

    row_free(img_files);
    return 0;
}

/**
 * Gets the image from the microservice by game ID and loads into memory. Code
 * partly generated by curl command --libcurl.
 *
 * Doesn't have boxart for japanese games.
 *
 * Equivalent to: curl -sL URL
 */
D_String *get_img_by_id(const char *game_id)
{
    long status_code = 0;
    char url[128];
    snprintf(url, sizeof(url), "127.0.0.1:5002/api/images/%s.png", game_id);

    D_String *chunk = malloc(sizeof(D_String));
    chunk->data = malloc(1);
    chunk->size = 0;

    CURLcode result = curl_global_init(CURL_GLOBAL_ALL);
    if (result != CURLE_OK) return NULL;

    CURLcode ret;
    CURL *curl = curl_easy_init();
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, 102400L);
        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 1L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "curl/8.5.0");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 50L);
        curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_2TLS);
        curl_easy_setopt(curl, CURLOPT_FTP_SKIP_PASV_IP, 1L);
        curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);

        // Send data to callback
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);

        // Pass chunk to callback
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)chunk);

        ret = curl_easy_perform(curl);
        if (ret != CURLE_OK) {
            fprintf(stderr, "Error: %s\n", curl_easy_strerror(ret));
            return NULL;
        }
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status_code);
        curl_easy_cleanup(curl);
    }
    curl_global_cleanup();

    if (status_code != 200) {
        d_str_free(chunk);
        return NULL;
    }
    return chunk;
}

int viu_display_image(char *img_id, int width)
{
    char url[256];
    snprintf(url, sizeof(url), "127.0.0.1:5002/api/images/%s.png", img_id);
    D_String *img_json = get_req_service(url);

    cJSON *img = cJSON_Parse(img_json->data);
    if (!cJSON_IsObject(img)) {
        printf("  (no image)\n\n");
        d_str_free(img_json);
        return 1;
    }
    cJSON *img_data = cJSON_GetObjectItem(img, "image_data");
    size_t img_data_len = strlen(img_data->valuestring);

    char *img_data_decoded = malloc(sizeof(char) * (img_data_len + 1));
    size_t out_len;
    base64_decode(img_data->valuestring, img_data_len, img_data_decoded, &out_len, 0);

    char command[64];
    snprintf(command, sizeof(command), "viu - -x 2 -w %d", width);
    FILE *p = popen(command, "w");
    if (!p) return 1;

    size_t rc = fwrite(img_data_decoded, sizeof(*img_data_decoded), out_len, p);
    if (rc == -1) return 1;

    printf("\n");

    pclose(p);
    free(img_data_decoded);
    cJSON_Delete(img);
    return 0;
}


// random string service ------------------------------------------------------

/**
 * Gets a random string from the microservice by group
 */
D_String *get_random_msg(const char *group)
{
    char url[128];
    snprintf(url, sizeof(url), "127.0.0.1:5011/api/random-string/%s", group);
    return get_req_service(url);
}


// Statistics service ---------------------------------------------------------

void display_statistics(sqlite3 *db)
{
    D_String *req_json = d_str_init("{\"records\": ");
    collection_to_json_arr(db, req_json);
    d_str_append(req_json, "}");

    D_String *response = post_req_service("127.0.0.1:5012/api/stats", req_json);

    //printf("%s\n", response->data);
    cJSON *json_obj = cJSON_Parse(response->data);
    if (json_obj == NULL) die_db("error parsing json in display_statistics", db);

    cJSON *frac = cJSON_GetObjectItem(json_obj, "frac_completed");
    cJSON *carts = cJSON_GetObjectItem(json_obj, "carts");
    cJSON *in_box = cJSON_GetObjectItem(json_obj, "in_box");
    cJSON *manuals = cJSON_GetObjectItem(json_obj, "manuals");
    cJSON *sealed = cJSON_GetObjectItem(json_obj, "sealed");

    cJSON *top_dev = cJSON_GetObjectItem(json_obj, "top_dev");
    cJSON *top_dev_g = cJSON_GetArrayItem(top_dev, 0);
    cJSON *top_dev_s = cJSON_GetArrayItem(top_dev, 1);

    cJSON *top_pub = cJSON_GetObjectItem(json_obj, "top_pub");
    cJSON *top_pub_g = cJSON_GetArrayItem(top_pub, 0);
    cJSON *top_pub_s = cJSON_GetArrayItem(top_pub, 1);

    cJSON *top_genre = cJSON_GetObjectItem(json_obj, "top_genre");
    cJSON *top_genre_g = cJSON_GetArrayItem(top_genre, 0);
    cJSON *top_genre_s = cJSON_GetArrayItem(top_genre, 1);

    cJSON *high_score = cJSON_GetObjectItem(json_obj, "high_score");
    cJSON *high_score_s = cJSON_GetArrayItem(high_score, 0);
    cJSON *high_score_n = cJSON_GetArrayItem(high_score, 1);

    cJSON *low_score = cJSON_GetObjectItem(json_obj, "low_score");
    cJSON *low_score_s = cJSON_GetArrayItem(low_score, 0);
    cJSON *low_score_n = cJSON_GetArrayItem(low_score, 1);

    cJSON *milestones = cJSON_GetObjectItem(json_obj, "milestones");

    print_bar(70);
    printf(G_ON"  Percentage completed:"C_OFF" %.2f%%\n", frac->valuedouble*100);
    printf(G_ON"  Number of carts:"C_OFF" %d\n", carts->valueint);
    printf(G_ON"  Number of games in box:"C_OFF" %d\n", in_box->valueint);
    printf(G_ON"  Number of manuals:"C_OFF" %d\n", manuals->valueint);
    printf(G_ON"  Number of sealed games:"C_OFF" %d\n\n", sealed->valueint);
    printf(G_ON"  Top developer:"C_OFF" %s (%d games)\n", top_dev_g->valuestring, top_dev_s->valueint);
    printf(G_ON"  Top publisher:"C_OFF" %s (%d games)\n", top_pub_g->valuestring, top_pub_s->valueint);
    printf(G_ON"  Top genre:"C_OFF"     %s (%d games)\n\n", top_genre_g->valuestring, top_genre_s->valueint);
    printf(G_ON"  Your highest rated game:"C_OFF" %s (%.1f / 10.0)\n", high_score_n->valuestring, high_score_s->valuedouble);
    printf(G_ON"  Your lowest rated game:"C_OFF"  %s (%.1f / 10.0)\n\n", low_score_n->valuestring, low_score_s->valuedouble);

    printf(G_ON"  Milestones:\n");
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, milestones) {
        if (item->valuestring != NULL)
            printf(Y_ON"  %s"C_OFF"\n", item->valuestring);
    }
    print_bar(70);

    cJSON_Delete(json_obj);
    d_str_free(response);
    d_str_free(req_json);
}

// Trivia game ----------------------------------------------------------------

void trivia_game(sqlite3 *db)
{
    D_String *req_json = d_str_init("{\"records\": ");
    collection_to_json_arr(db, req_json);
    d_str_append(req_json, "}");

    D_String *response = post_req_service("127.0.0.1:5013/api/trivia", req_json);

    printf("%s\n", response->data);

    cJSON *trivia_obj = cJSON_Parse(response->data);
    cJSON *question = cJSON_GetObjectItem(trivia_obj, "question");
    cJSON *answer = cJSON_GetObjectItem(trivia_obj, "answer");

    print_bar(70);
    printf(G_ON"  Trivia Question: "Y_ON"%s"C_OFF"\n", question->valuestring);
    print_bar(70);

    char input_buf[256];
    get_input_str(input_buf, sizeof(input_buf));

    if (!strncmp(answer->valuestring, input_buf, strlen(answer->valuestring))) {
        printf(Y_ON"CORRECT!!"C_OFF" Great Job!\n\n");
    } else {
        printf(R_ON"WRONG!!"C_OFF" The correct answer is: "Y_ON"%s"C_OFF"\n"
               "Better luck next time!\n\n", answer->valuestring);
    }

    req_json->size = 0;
    d_str_append(req_json, "{\"trivia\": ");
    d_str_append(req_json, response->data);
    d_str_append(req_json, ", \"answer\": \"");
    d_str_append(req_json, input_buf);
    d_str_append(req_json, "\"}");

    d_str_free(response);
    response = post_req_service("127.0.0.1:5013/api/trivia/update-score", req_json);

    cJSON *score = cJSON_Parse(response->data);
    cJSON *correct = cJSON_GetObjectItem(score, "correct");
    cJSON *incorrect = cJSON_GetObjectItem(score, "incorrect");

    printf("Score:\n"Y_ON"Correct answers:     "C_OFF"%d\n"
           R_ON"Incorrect answers:   "C_OFF"%d\n\n",
           correct->valueint, incorrect->valueint);

    cJSON_Delete(score);
    cJSON_Delete(trivia_obj);
    d_str_free(req_json);
    d_str_free(response);
}
