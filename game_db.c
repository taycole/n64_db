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
#include <sqlite3.h>

// reference for sqlite wrapper function --------------------------------------
// int sqlite3_exec(
//   sqlite3*,                                  /* An open database */
//   const char *sql,                           /* SQL to be evaluated */
//   int (*callback)(void*,int,char**,char**),  /* Callback function */
//   void *,                                    /* 1st argument to callback */
//   char **errmsg                              /* Error msg written here */
// );

// Defines, structs -----------------------------------------------------------

// Terminal escape sequences to color text Red, Green or Blue
#define     R_ON     "\x1b[31m"
#define     G_ON     "\x1b[32m"
#define     B_ON     "\x1b[34m"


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
void print_collection(Table *collection, const char option);

// sqlite3 callback functions
int get_select_result(void *table, int col_count, char **strings_obtained, char **col_names);

// Database CRUD actions
void reset_database(sqlite3 *db);
void add_to_collection(sqlite3 *db, Row *game_row);
void display_collection(sqlite3 *db);
void delete_from_collection(sqlite3 *db, Row *game);

// Menus
void menu_add_game(sqlite3 *db);
void menu_delete_game(sqlite3 *db);


int main(void)
{
    sqlite3 *db;
    int rc;
    char option = '0';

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

    // Main Menu
    while (option != '5') {
        printf(G_ON
               "|---------------------------------------|\n"
               "|               "C_OFF"Main Menu"G_ON"               |\n"
               "|---------------------------------------|\n"
               "|"C_OFF"Choose an option:"G_ON"                      |\n"
               "|"B_ON"(1) "C_OFF"Display current collection"G_ON"         |\n"
               "|"B_ON"(2) "C_OFF"Add a game to the collection"G_ON"       |\n"
               "|"B_ON"(3) "C_OFF"Delete a game from your collection"G_ON" |\n"
               "|"B_ON"(4) "C_OFF"Create or reset the database"G_ON"       |\n"
               "|"B_ON"(5) "C_OFF"Exit program"G_ON"                       |\n"
               "|---------------------------------------|\n"
               C_OFF);

        option = get_input_char("12345");

        switch(option) {
        case '1':
            display_collection(db);
            break;
        case '2':
            menu_add_game(db);
            break;
        case '3':
            menu_delete_game(db);
            break;
        case '4':
            reset_database(db);
            break;
        case '5':
            printf("Bye!!\n");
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

D_String **row_get_field_arr(Row *r)
{
    return r->data;
}

D_String *row_get_field(Row *r, size_t x)
{
    return r->data[x];
}

char *row_get_field_str(Row *r, size_t x)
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

Row *table_get_row(Table *t, size_t x)
{
    return t->data[x];
}

D_String **table_get_field_arr(Table *t, size_t x)
{
    return t->data[x]->data;
}

D_String *table_get_field(Table *t, size_t x, size_t y)
{
    return t->data[x]->data[y];
}

char *table_get_field_str(Table *t, size_t x, size_t y)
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
 * in indexes 6, 7, 8, 9 of row.
 */
void get_checkbox_vals(Row *game_info, char *checkbox)
{
    for (size_t i = 6; i < 10; i++) {
        char *val = row_get_field_str(game_info, i);
        if (val[0] == '1')
            checkbox[i-6] = 'X';
        else
            checkbox[i-6] = ' ';
    }
}

/**
 * Print game info for games in collection. Asks user if they want to display
 * it all or just a list of titles.
 * TODO: Use image service to display the box art.
 */
void print_collection(Table *collection, const char option)
{
    // Titles only
    if (option == '2') {
        print_bar(44);
        for (size_t i = 0; i < collection->size; i++) {
            printf(G_ON"|  Title:"C_OFF" %-35s"G_ON"|\n", table_get_field_str(collection, i, 0));
            print_bar(44);
        }
        return;
    }
    // Everything
    print_bar(57);
    for (size_t i = 0; i < collection->size; i++) {
        Row *game_info = table_get_row(collection, i);
        char checkbox[4];
        get_checkbox_vals(game_info, checkbox);
        printf(G_ON
               "| Title:"C_OFF" %-49s"G_ON"|\n"
               "| Release Date:"C_OFF" %-42s"G_ON"|\n"
               "| Developer:"C_OFF" %-45s"G_ON"|\n"
               "| Publisher:"C_OFF" %-45s"G_ON"|\n"
               "| Genre:"C_OFF" %-49s"G_ON"|\n"
               "| Score:"C_OFF" %-49s"G_ON"|\n"
               "| Condition:"C_OFF" cart "R_ON"[%c]"C_OFF", boxed "R_ON"[%c]"C_OFF
                            ", manual "R_ON"[%c]"C_OFF", sealed "R_ON"[%c]"C_OFF"  "G_ON"|\n"
               C_OFF,
               row_get_field_str(game_info, 0), row_get_field_str(game_info, 1),
               row_get_field_str(game_info, 2), row_get_field_str(game_info, 3),
               row_get_field_str(game_info, 4), row_get_field_str(game_info, 5),
               checkbox[0], checkbox[1], checkbox[2], checkbox[3]);
        print_bar(57);
    }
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
           game_row->data[1]->data, game_id);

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
    // load all the data
    Table *collection = table_init();

    char *command = "SELECT game_data.title, game_data.release_date, "
                           "game_data.developer, game_data.publisher, "
                           "game_data.genre, game_data.score, "
                           "collection.cart, collection.boxed, "
                           "collection.manual, collection.sealed "
                    "FROM game_data JOIN collection "
                    "ON collection.game_id = game_data.game_id";

    int rc = sqlite3_exec(db, command, get_select_result, collection, NULL);
    if (rc) die_db("sqlite3_exec in display_collection", db);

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
        print_collection(collection, option);
    printf("\n");

    table_free(collection);
    printf("Back to main menu...\n\n");
}

/**
 * Delete: Remove a game from your collection
 */
void delete_from_collection(sqlite3 *db, Row *game)
{
    printf("Deleting game \"%s\" (ID: %s)...\n",
           row_get_field_str(game, 0), row_get_field_str(game, 10));

    char command[128];
    snprintf(command, sizeof(command),
             "DELETE FROM collection WHERE collection_id=%s;",
             row_get_field_str(game, 11));

    int rc = sqlite3_exec(db, command, NULL, NULL, NULL);
    if (rc) die_db("delete_from_collection failed to run command", db);

    printf("Done!\n\n");
}

// Menus for CLI --------------------------------------------------------------

/**
 * Sub-menu to add a game to the collection.
 */
void menu_add_game(sqlite3 *db)
{
    char input_buf[128];
    Table *game_data_result = table_init();
    D_String **game_info = NULL;

    // Repeats based on user input
    while (1) {
        printf("Enter title of game to add:\n");
        if (get_input_str(input_buf, sizeof(input_buf)))
            die_db("menu_add_game error getting user input", db);

        // TODO: Use search and filter here for multiple options
        printf("\n\nYou entered: \"%s\". Checking if it exists in game_data...\n", input_buf);

        char command[384 + sizeof(input_buf)];
        snprintf(command, sizeof(command),
                 "SELECT game_data.game_id, game_data.title, game_data.release_date, "
                        "game_data.developer, game_data.publisher, game_data.genre, "
                        "game_data.score, collection.game_id "
                 "FROM game_data LEFT JOIN collection "
                 "ON game_data.game_id=collection.game_id "
                 "WHERE game_data.title=\"%s\";", input_buf);

        int rc = sqlite3_exec(db, command, get_select_result, game_data_result, NULL);
        if (rc) die_db("menu_add_game failed to run command", db);

        if (game_data_result->size == 0) {
            printf("Looks like the database doesn't have that game!\n"
                   "Try again?\n(y/n) ");

            char option = get_input_char("yn");
            if (option != 'y') {
                printf("Back to main menu...\n");
                table_free(game_data_result);
                return;
            }
            continue;
        }
        game_info = table_get_field_arr(game_data_result, 0);

        if (game_info[7]->size != 0) {
            printf("Looks like you already have that game in your collection!\n"
                   "Try again?\n(y/n) ");

            char option = get_input_char("yn");
            if (option != 'y') {
                printf("Back to main menu...\n");
                table_free(game_data_result);
                return;
            }
            table_free(game_data_result);
            game_data_result = table_init();
            continue;
        }
        break;
    }

    printf("Game found! Here's the info:\n\n");

    print_bar(57);
    printf(G_ON
           "| Title: "C_OFF"%-49s"G_ON"|\n"
           "| Release Year: "C_OFF"%-42s"G_ON"|\n"
           "| Developer: "C_OFF"%-45s"G_ON"|\n"
           "| Publisher: "C_OFF"%-45s"G_ON"|\n"
           "| Genre: "C_OFF"%-49s"G_ON"|\n"
           "| Score: "C_OFF"%-49s"G_ON"|\n"
           C_OFF,
           game_info[1]->data, game_info[2]->data, game_info[3]->data,
           game_info[4]->data, game_info[5]->data, game_info[6]->data);
    print_bar(57);

    printf("\nAdd to collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        add_to_collection(db, game_data_result->data[0]);
    else
        printf("Back to main menu...\n\n");

    table_free(game_data_result);
}

/**
 * Sub-menu for finding and deleting a game from the collection
 */
void menu_delete_game(sqlite3 *db)
{
    char input_buf[128];
    Table *game_from_collection = table_init();

    while (1) {
        printf("Enter title of game to delete:\n");
        if (get_input_str(input_buf, sizeof(input_buf)))
            die_db("menu_delete_game error getting user input", db);

        printf("\nYou entered: \"%s\". Checking if exists in collection...\n\n", input_buf);

        char command[512];
        snprintf(command, sizeof(command),
                 "SELECT game_data.title, game_data.release_date, "
                        "game_data.developer, game_data.publisher, "
                        "game_data.genre, game_data.score, "
                        "collection.cart, collection.boxed, "
                        "collection.manual, collection.sealed, "
                        "collection.game_id, collection.collection_id "
                 "FROM game_data JOIN collection "
                 "ON collection.game_id = game_data.game_id "
                 "WHERE game_data.title=\"%s\";", input_buf);

        int rc = sqlite3_exec(db, command, get_select_result, game_from_collection, NULL);
        if (rc) die_db("menu_delete_game failed to run command", db);

        if (game_from_collection->size == 0) {
            printf("Looks like you don't have that game in your collection!\n"
                   "Try again?\n(y/n)");

            char option = get_input_char("yn");
            printf("\n");
            if (option != 'y') {
                printf("Back to main menu...\n");
                return;
            }
            continue;
        }
        break;
    }

    printf("Game found! Here's the info:\n");
    print_collection(game_from_collection, '1');

    printf("Are you sure you want to delete this from your collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        delete_from_collection(db, table_get_row(game_from_collection, 0));
    else
        printf("Back to main menu...\n\n");

    table_free(game_from_collection);
}
