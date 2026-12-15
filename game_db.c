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
#include <assert.h>
#include <time.h>

#include <sqlite3.h>


// Defines, structs -----------------------------------------------------------

// Terminal escape sequences to color text
#define     R_ON     "\x1b[31m" // Red
#define     G_ON     "\x1b[32m" // Green
#define     Y_ON     "\x1b[33m" // Yellow
#define     B_ON     "\x1b[34m" // Blue
#define     M_ON     "\x1b[35m" // Magenta

#define     C_OFF    "\x1b[0m" // Back to normal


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

Table *table_init(void);
void table_free(Table *t);
void table_resize(Table *t, size_t new_capacity);
void table_append_row(Table *t, Row *r);

D_String *table_get_field(Table *t, size_t row_idx, const char *colname);
char *table_get_field_str(Table *t, size_t row_idx, const char *colname);

// Helper functions
void die_db(const char *msg, sqlite3 *db);
D_String *read_file_to_buf(const char* filename);
char get_input_char(const char *valid_chars);
int get_input_str(char *input_buf, int buf_size);
void print_bar(int length);
void get_checkbox_vals(Table *t, size_t row_idx, char *checkbox);
void print_game_table(sqlite3 *db, Table *game_table, const char option, int img_width);
Table *select_to_table(sqlite3 *db, const char* command, const char *param);

// sqlite3 callback functions
int get_select_result(void *table, int col_count, char **strings_obtained, char **col_names);

// Database CRUD actions
void reset_database(sqlite3 *db);
void add_to_collection(sqlite3 *db, Table *t, size_t row_idx);
void display_collection(sqlite3 *db);
void update_from_collection(sqlite3 *db, Table *t, size_t row_idx);
void delete_from_collection(sqlite3 *db, Table *t, size_t row_idx);

// Menus
void menu_browse_collection(sqlite3 *db);
void menu_add_game(sqlite3 *db);
void menu_update_game(sqlite3 *db);
void menu_delete_game(sqlite3 *db);

// Filter by string containment and print
void filter_and_print(sqlite3 *db, const char *table_name, const char *value);

// Display images
void upload_all_images(sqlite3 *db, const char *dirname);
int viu_display_image(sqlite3 *db, char *img_id, int width);

// for random fact on startup and random goodbye
const char *get_random_msg(const char *group);

// Calculate and display statistics on game collection
void display_statistics(sqlite3 *db);

// Trivia game
void trivia_game(sqlite3 *db);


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

        "Interact with the database via the given options.\n\n");

    rc = sqlite3_open("./n64_database.db", &db);
    if (rc) die_db("Couldn't open database", db);

    printf(Y_ON"Random Fact: %s\n\n"C_OFF, get_random_msg("facts"));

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
            printf(M_ON"%s\n\n"C_OFF, get_random_msg("goodbye"));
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

void d_strn_append(D_String *str_arr, const char *s, int s_len)
{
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

D_String *table_get_field(Table *t, size_t row_idx, const char *colname)
{
    assert(row_idx > 0 && row_idx < t->size);

    Row *header_row = t->data[0];
    Row *r = t->data[row_idx];

    for (size_t i = 0; i < r->size; i++) {
        D_String *h = header_row->data[i];
        D_String *f = r->data[i];
        if (!strncmp(h->data, colname, h->size))
            return f;
    }
    return NULL;
}

inline char *table_get_field_str(Table *t, size_t row_idx, const char *colname)
{
    D_String *f = table_get_field(t, row_idx, colname);
    return f->data;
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
void get_checkbox_vals(Table *t, size_t row_idx, char *checkbox)
{
    const char *cart = table_get_field_str(t, row_idx, "cart");
    checkbox[0] = (cart[0] == '1') ? 'X' : ' ';

    const char *boxed = table_get_field_str(t, row_idx, "boxed");
    checkbox[1] = (boxed[0] == '1') ? 'X' : ' ';

    const char *manual = table_get_field_str(t, row_idx, "manual");
    checkbox[2] = (manual[0] == '1') ? 'X' : ' ';

    const char *sealed = table_get_field_str(t, row_idx, "sealed");
    checkbox[3] = (sealed[0] == '1') ? 'X' : ' ';
}

/**
 * Print game info for games in collection. Asks user if they want to display
 * it all or just a list of titles.
 */
void print_game_table(sqlite3 *db, Table *game_table, const char option, int img_width)
{
    // Titles only
    if (option == '2') {
        print_bar(57);
        for (size_t i = 1; i < game_table->size; i++) {
            char checkbox[4];
            get_checkbox_vals(game_table, i, checkbox);
            printf(G_ON
                   "  Title:"C_OFF" %s"G_ON"\n"
                   "  Condition:"C_OFF" cart "R_ON"[%c]"C_OFF", boxed "R_ON"[%c]"C_OFF
                   ", manual "R_ON"[%c]"C_OFF", sealed "R_ON"[%c]"C_OFF"  "G_ON"\n",
                   table_get_field_str(game_table, i, "title"),
                   checkbox[0], checkbox[1], checkbox[2], checkbox[3]);
            print_bar(57);
        }
        return;
    }
    // Game info only, for games not in collection
    if (option == '3') {
        print_bar(57);

        viu_display_image(db, table_get_field_str(game_table, 1, "game_id"), img_width);

        printf(G_ON
               "  Title: "C_OFF"%s"G_ON"\n"
               "  Release Year: "C_OFF"%s"G_ON"\n"
               "  Developer: "C_OFF"%s"G_ON"\n"
               "  Publisher: "C_OFF"%s"G_ON"\n"
               "  Genre: "C_OFF"%s"G_ON"\n"
               "  Score: "C_OFF"%s"G_ON"\n"
               C_OFF,
               table_get_field_str(game_table, 1, "title"), table_get_field_str(game_table, 1, "release_date"),
               table_get_field_str(game_table, 1, "developer"), table_get_field_str(game_table, 1, "publisher"),
               table_get_field_str(game_table, 1, "genre"), table_get_field_str(game_table, 1, "score"));
        print_bar(57);
        return;
    }
    // Everything for a collection item
    print_bar(57);
    for (size_t i = 1; i < game_table->size; i++) {
        char checkbox[4];
        get_checkbox_vals(game_table, i, checkbox);

        viu_display_image(db, table_get_field_str(game_table, i, "game_id"), img_width);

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
               table_get_field_str(game_table, i, "title"), table_get_field_str(game_table, i, "release_date"),
               table_get_field_str(game_table, i, "developer"), table_get_field_str(game_table, i, "publisher"),
               table_get_field_str(game_table, i, "genre"), table_get_field_str(game_table, i, "score"),
               checkbox[0], checkbox[1], checkbox[2], checkbox[3]);
        print_bar(57);
    }
}

/**
 * Helper function to load SQLite command result to a table
 * TODO: rewrite to use bind
 */
Table *select_to_table(sqlite3 *db, const char *command, const char *param)
{
    sqlite3_stmt *stmt;

    int rc = sqlite3_prepare_v2(db, command, -1, &stmt, NULL);
    if (rc != SQLITE_OK) die_db("Error with prepare stmt in select_to_table", db);

    sqlite3_bind_text(stmt, 1, param, -1, SQLITE_STATIC);

    Table *t = table_init();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        D_String *curr_col = NULL;
        int col_count = sqlite3_column_count(stmt);

        if (t->size == 0) {
            Row *header_row = row_init();
            for (int i = 0; i < col_count; i++) {
                curr_col = d_str_init(NULL);
                const char *col = sqlite3_column_name(stmt, i);
                if (col != NULL)
                    d_str_append(curr_col, col);

                row_append_field(header_row, curr_col);
            }
            table_append_row(t, header_row);
        }
        Row *game_row = row_init();
        for (int i = 0; i < col_count; i++) {
            curr_col = d_str_init(NULL);
            const char *col = (const char *)sqlite3_column_text(stmt, i);
            if (col != NULL)
                d_str_append(curr_col, col);

            row_append_field(game_row, curr_col);
        }
        table_append_row(t, game_row);
    }
    rc = sqlite3_finalize(stmt);
    if (rc != SQLITE_OK) die_db("error finalizing stmt in select_to_table", db);

    return t;
}

/**
 * Loads game info as the JOIN of game_data and collection tables to
 * memory. Searches by title.
 * TODO: Change to use a prepared statement with bind
 */
Table *game_to_table(sqlite3 *db, const char *title)
{
    const char *command = (
             "SELECT collection.game_id, collection.collection_id, "
                    "game_data.title, game_data.release_date, "
                    "game_data.developer, game_data.publisher, "
                    "game_data.genre, game_data.score, "
                    "collection.cart, collection.boxed, "
                    "collection.manual, collection.sealed "
             "FROM game_data JOIN collection "
             "ON collection.game_id = game_data.game_id "
             "WHERE game_data.title = ?;"
    );

    return select_to_table(db, command, title);
}

// sqlite3 callback functions -------------------------------------------------
// Format: int (*callback)(void *, int, char **, char **)

/**
 * Callback function to load result of SQL query to a Table
 */
int get_select_result(void *table, int col_count, char **strings_obtained, char **col_names)
{
    Table *t = (Table *)table;

    if (t->size == 0) {
        Row *header_row = row_init();
        D_String *col = NULL;
        for (int i = 0; i < col_count; i++) {
            col = d_str_init(NULL);
            if (col_names[i] != NULL)
                d_str_append(col, col_names[i]);

            row_append_field(header_row, col);
        }
        table_append_row(t, header_row);
    }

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
    if (option != 'y') {
        printf("Backtracking, no reset\n\n");
        return;
    }

    D_String *command = read_file_to_buf("./n64_ddl.sql");
    if (!command) die_db("Error loading file in reset_database", db);

    int rc = sqlite3_exec(db, command->data, NULL, NULL, NULL);
    if (rc) die_db("sqlite3_exec in reset_database", db);

    d_str_free(command);

    printf("uploading all images. . .\n");
    upload_all_images(db, "./boxart_by_id");

    printf("Database reset!!\n\n");
}

/**
 * Create: Add a game to the collection
 */
void add_to_collection(sqlite3 *db, Table *t, size_t row_idx)
{
    char *game_id = table_get_field_str(t, row_idx, "game_id");
    printf("Adding game: \"%s\" (ID: %s)\n\nEnter collection details:\n\n",
           table_get_field_str(t, row_idx, "title"), game_id);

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
    const char *command = (
        "SELECT game_data.game_id, collection.collection_id,"
               "game_data.title, game_data.release_date, "
               "game_data.developer, game_data.publisher, "
               "game_data.genre, game_data.score, "
               "collection.cart, collection.boxed, "
               "collection.manual, collection.sealed "
        "FROM game_data JOIN collection "
        "ON collection.game_id = game_data.game_id"
    );

    Table *collection = table_init();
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
        print_game_table(db, collection, option, 15);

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

            filter_and_print(db, "collection", input_buf);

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
void update_from_collection(sqlite3 *db, Table *t, size_t row_idx)
{
    const char *collection_id = table_get_field_str(t, row_idx, "collection_id");

    printf("Updating game \"%s\" (ID: %s)...\n",
           table_get_field_str(t, row_idx, "title"), table_get_field_str(t, row_idx, "game_id"));

    int c_info[4] = {
        table_get_field_str(t, row_idx, "cart")[0] - 48,
        table_get_field_str(t, row_idx, "boxed")[0] - 48,
        table_get_field_str(t, row_idx, "manual")[0] - 48,
        table_get_field_str(t, row_idx, "sealed")[0] - 48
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
void delete_from_collection(sqlite3 *db, Table *t, size_t row_idx)
{
    printf("Deleting game \"%s\" (ID: %s)...\n",
           table_get_field_str(t, row_idx, "title"), table_get_field_str(t, row_idx, "game_id"));

    char command[128];
    snprintf(command, sizeof(command),
             "DELETE FROM collection WHERE collection_id=%s;",
             table_get_field_str(t, row_idx, "collection_id"));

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
                print_game_table(db, game, '1', 24);
                table_free(game);
            }
            break;
        case '3':
            //display_statistics(db);
            break;
        case '4':
            //trivia_game(db);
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

        const char *command = (
             "SELECT game_data.game_id, collection.collection_id, "
                    "game_data.title, game_data.release_date, "
                    "game_data.developer, game_data.publisher, "
                    "game_data.genre, game_data.score "
             "FROM game_data LEFT JOIN collection "
             "ON game_data.game_id=collection.game_id "
             "WHERE game_data.title = ?;"
        );
        game_data_result = select_to_table(db, command, input_buf);

        if (game_data_result->size == 0) {
            table_free(game_data_result);
            printf("Looks like the database doesn't have that game!\n"
                   "Here are the closest matches:\n\n");

            filter_and_print(db, "game_data", input_buf);

            printf("\nTry again?\n(y/n) ");

            char option = get_input_char("yn");
            if (option != 'y') {
                printf("Back to main menu...\n");
                return;
            }
            continue;
        }

        // Found a game, checking if collection ID is null (not in collection)
        D_String *collection_id = table_get_field(game_data_result, 1, "collection_id");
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

    print_game_table(db, game_data_result, '3', 24);

    printf("\nAdd to collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        add_to_collection(db, game_data_result, 1);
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
    print_game_table(db, game_from_collection, '1', 24);

    printf("Are you sure you want to update this game in your collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        update_from_collection(db, game_from_collection, 1);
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
    print_game_table(db, game_from_collection, '1', 24);

    printf("Are you sure you want to delete this from your collection?\n(y/n) ");

    char option = get_input_char("yn");
    if (option == 'y')
        delete_from_collection(db, game_from_collection, 1);
    else
        printf("Back to main menu...\n\n");

    table_free(game_from_collection);
}


// Filter service -------------------------------------------------------------

/**
 * Searches a table for a value within a field and then prints the closest
 * matching result by testing for string containment.
 */
void filter_and_print(sqlite3 *db, const char *table_name, const char *value)
{
    const char *command = NULL;
    if (!strcmp(table_name, "game_data")) {
        command = "SELECT title FROM game_data;";
    }
    else if (!strcmp(table_name, "collection")) {
        command = "SELECT title "
                  "FROM game_data JOIN collection "
                  "ON game_data.game_id = collection.game_id;";
    }
    else {
        die_db("incorrect table_name in filter_and_print", db);
    }
    Table *t = table_init();
    int rc = sqlite3_exec(db, command, get_select_result, t, NULL);
    if (rc) die_db("sqlite3_exec in filter_and_print", db);

    print_bar(57);
    for (size_t i = 1; i < t->size; i++) {
        D_String *f = table_get_field(t, i, "title");
        if (strstr(f->data, value) != NULL)
            printf("  %s\n", f->data);
    }
    print_bar(57);
    table_free(t);
}

// Image ----------------------------------------------------------------------

/**
 * Helper function to upload all the images to the database that correspond to
 * the game_data table.
 */
void upload_all_images(sqlite3 *db, const char *dirname)
{
    // (re)upload all the boxart images to the database
    struct dirent *entry;
    DIR *dir = opendir(dirname);
    if (dir == NULL) die_db("error reading boxart directory in reset_database", db);

    while ((entry = readdir(dir)) != NULL) {
        if (*entry->d_name == '.') continue;

        char filepath[512];
        snprintf(filepath, sizeof(filepath), "%s/%s", dirname, entry->d_name);

        FILE *img_fp = fopen(filepath, "rb");
        if (!img_fp) die_db("error opening image file in reset_database", db);

        D_String *img_data = d_str_init(NULL);
        size_t chunksize = 4096, nread = 0;
        char data[chunksize];
        while ((nread = fread(data, sizeof(*data), chunksize, img_fp)) > 0)
            d_strn_append(img_data, data, nread);

        fclose(img_fp);

        D_String *name = d_str_init(entry->d_name);
        char mimetype[128];
        snprintf(mimetype, sizeof(mimetype), "image/%s", &name->data[name->size - 3]);
        name->size -= 4;
        name->data[name->size] = 0;

        sqlite3_stmt *stmt;
        const char *sql = "INSERT INTO boxart (id, image_data, mimetype) VALUES (?, ?, ?);";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
        if (rc != SQLITE_OK) die_db("Error with prepare stmt in reset_database", db);

        sqlite3_bind_text(stmt, 1, name->data, -1, SQLITE_STATIC);
        sqlite3_bind_blob(stmt, 2, img_data->data, sizeof(*img_data->data) * img_data->size, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, mimetype, -1, SQLITE_STATIC);

        rc = sqlite3_step(stmt);
        if (rc != SQLITE_DONE) die_db("error running prepared stmt in reset_database", db);

        rc = sqlite3_finalize(stmt);
        if (rc != SQLITE_OK) die_db("error finalizing stmt in reset_database", db);

        d_str_free(name);
        d_str_free(img_data);
    }
    closedir(dir);
}

int viu_display_image(sqlite3 *db, char *img_id, int width)
{
    sqlite3_stmt *stmt;
    const char *command = "SELECT image_data FROM boxart WHERE id = ?;";

    int rc = sqlite3_prepare(db, command, -1, &stmt, NULL);
    if (rc != SQLITE_OK) die_db("error in viu_display_image", db);

    sqlite3_bind_text(stmt, 1, img_id, -1, SQLITE_STATIC);

    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        const char *img_data = sqlite3_column_blob(stmt, 0);
        int img_size = sqlite3_column_bytes(stmt, 0);

        char command[64];
        snprintf(command, sizeof(command), "viu - -x 2 -w %d", width);
        FILE *p = popen(command, "w");
        if (!p) return 1;

        size_t rc = fwrite(img_data, sizeof(*img_data), img_size, p);
        if (rc == -1) return 1;

        printf("\n");
        pclose(p);
    }
    else {
        die_db("Error running prepped stmt in viu_display_image", db);
    }
    sqlite3_finalize(stmt);
    return 0;
}



// random string service ------------------------------------------------------

/**
 * Gets a random string from the microservice by group
 */
const char *get_random_msg(const char *group)
{
    static const char *facts[] = {
        "The final N64 cartridge game ever made was \"Tony Hawk's Pro Skater\", released in 2002.",
        "The original code name for the N64 was \"Project Reality.\"",
        "By 2009, the N64 had sold 32.93 million units.",
        "The N64 was the first 64-bit processor console.",
        "The N64's controller was the first to ever feature an analog stick.",
        "A successful lawsuit against Nintendo forced them to give gloves to players since the N64 controller stick could cause blisters",
        "The N64 was released in a variety of different colors: Gray, Green, Blue, Orange, Red, Black and Pink!",
        "The Japanese release of Tetris 64 included a Bio Sensor that you attach to your ear to track your blood pressure."
    };
    static const int facts_size = 8;

    static const char *goodbye[] = {
        "GAME OVER!",
        "Mama mia!",
        "Is this the end of Alaron?",
        "OK!!!",
        "TEN!! EIGHTY!",
        "Bwaaaaaaaaaa!",
        "PLASMA!",
        "The flow of time is always cruel..."
    };
    static const int goodbye_size = 8;

    srand(time(0));
    int index = rand();

    if (!strcmp(group, "facts"))
        return facts[index % facts_size];

    if (!strcmp(group, "goodbye"))
        return goodbye[index % goodbye_size];

    return NULL;
}


// Statistics service ---------------------------------------------------------

/*
  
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

*/
