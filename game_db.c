// game_db.c
//
// Course project for CS361. Implements a SQLite database for retro game
// collecting with a CLI. Focused on N64 games for now. Requires SQLite3.
//
// Author: Taylor Cole

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <sqlite3.h>

// ------------ reference for sqlite wrapper function --------
// int sqlite3_exec(
//   sqlite3*,                                  /* An open database */
//   const char *sql,                           /* SQL to be evaluated */
//   int (*callback)(void*,int,char**,char**),  /* Callback function */
//   void *,                                    /* 1st argument to callback */
//   char **errmsg                              /* Error msg written here */
// );


// Globals --------------------------------------------------------------------
char **db_err; // For SQLite3's errmsg


// Helper structs and functions -----------------------------------------------

/**
 * Helper function for error handling. Closes database before exiting.
 */
void die_db(const char *msg, sqlite3 *db)
{
    perror(msg);
    sqlite3_close(db);
    exit(1);
}

// Strings that can grow dynamically
typedef struct D_String {
    size_t size;
    size_t capacity;
    char *data;
} D_String;

/**
 * initialize dynamic string array with a given string or as empty if NULL
 * passed.
 */
D_String *d_str_init(const char *s)
{
    D_String *new_str = malloc(sizeof(D_String));

    if (s != NULL) {
        int s_len = strlen(s);
        new_str->size = s_len;
        new_str->capacity = s_len * 2;
        new_str->data = malloc(sizeof(*new_str->data) * new_str->capacity);
        memcpy(new_str->data, s, s_len);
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
    if (new_capacity > 0 && new_capacity >= str_arr->size) {
        str_arr->data = realloc(str_arr->data, new_capacity);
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

    memcpy(&str_arr->data[str_arr->size], s, s_len);
    str_arr->size += s_len;
}

/**
 * Gets user input and returns the first char as the chosen option.
 */
char get_input_char(void)
{
    char input_buf[256];
    char option;

    fflush(stdout);

    if (fgets(input_buf, sizeof(input_buf), stdin) == NULL)
        return '!';  // bad input

    sscanf(input_buf, "%c", &option);
    return option;
}

/**
 * Helper function to read a string from user input into the given
 * parameter. Strips the newline at the end.
 */
int get_input_str(char *input_buf, int buf_size)
{
    if (fgets(input_buf, buf_size, stdin) == NULL)
        return 1;

    //Strip the newline
    input_buf[strlen(input_buf) - 1] = '\0';
    return 0;
}

// sqlite3 callback functions -------------------------------------------------
// Format: int (*callback)(void *, int, char **, char **)

/**
 * Helper function to get one field from SQL query result.
 * TODO: replace with something more general
 */
int get_one_field(void *callback_arg, int col_count, char **strings_obtained, char **col_names)
{
    memcpy(callback_arg, strings_obtained[0], 8);
    return 0;
}


// Database CRUD functionality ------------------------------------------------

/**
 * Either creates or resets the database according to the DDL command.
 */
void reset_database(sqlite3 *db)
{
    char *command =
        "PRAGMA foreign_keys = ON;"

        "DROP TABLE IF EXISTS game_data;"
        "CREATE TABLE game_data ("
        "  game_id INT PRIMARY KEY not NULL,"
        "  title TEXT not NULL,"
        "  description TEXT,"
        "  release_date TEXT,"
        "  developer TEXT,"
        "  publisher TEXT,"
        "  genre TEXT,"
        "  score REAL"
        ");"

        "DROP TABLE IF EXISTS collection;"
        "CREATE TABLE collection ("
        "  collection_id INT PRIMARY KEY not NULL,"
        "  game_id INT UNIQUE not NULL,"
        "  cart BOOLEAN,"
        "  boxed BOOLEAN,"
        "  manual BOOLEAN,"
        "  sealed BOOLEAN,"
        "  FOREIGN KEY(game_id) REFERENCES game_data(game_id)"
        ");";

    printf("Are you sure you want to reset the database? "
           "Collection data will be lost.\n(y/n) > ");

    int option = get_input_char();
    printf("\n");

    if (option == 'y') {
        int rc = sqlite3_exec(db, command, NULL, NULL, db_err);
        if (rc) die_db("sqlite3_exec in reset_database", db);
        printf("Database reset!!\n\n");

        // Load data from csv with a shell command for now
        system("sqlite3 game_database.db \".import --csv --skip 1 game_data.csv game_data\"");
    } else {
        printf("Backtracking, no reset\n\n");
    }
}

/**
 * Create: Add a game to the collection
 */
void add_to_collection(sqlite3 *db, const char* game_id)
{
    //placeholder text
    printf("Adding game: \"Zelda: Ocarina of Time\" (ID: %s)\n\n"
           "Enter collection details:\n\n", game_id);

    // TODO: build SQL command with these
    printf("Do you have the cart?\n(y/n) > ");
    int option = get_input_char();

    printf("\nIs it in the box?\n(y/n) > ");
    option = get_input_char();

    printf("\nDo you have the manual?\n(y/n) > ");
    option = get_input_char();

    printf("\nIs it sealed?\n(y/n) > ");
    option = get_input_char();

    // sqlite3_exec here
    printf("\nSucessfully added the game to your collection!\n\n");
}

/**
 * Read: Print all games in current collection
 */
void display_collection(sqlite3 *db)
{
    printf("Here's your current collection:\n\n");

    // Placeholder text
    printf("|---------------------------------------------------------|\n"
           "| title: Zelda: Ocarina of Time                           |\n"
           "| release_date: 1998                                      |\n"
           "| developer: Nintendo                                     |\n"
           "| publisher: Nintendo                                     |\n"
           "| genre: Adventure                                        |\n"
           "| score: 10.0                                             |\n"
           "| Condition: cart [X], boxed [X], manual [X], sealed [X]  |\n"
           "|---------------------------------------------------------|\n"
           "| title: Donkey Kong 64                                   |\n"
           "| release_date: 1999                                      |\n"
           "| developer: Rare                                         |\n"
           "| publisher: Nintendo                                     |\n"
           "| genre: Platform                                         |\n"
           "| score: 9.0                                              |\n"
           "| Condition: cart [X], boxed [ ], manual [X], sealed [ ]  |\n"
           "|---------------------------------------------------------|\n\n");

    printf("\n\n");
}

/**
 * Delete: Remove a game from your collection
 */
void delete_from_collection(sqlite3 *db, const char* game_id)
{
    // Placeholder text
    printf("Deleting game \"Zelda: Ocarina of Time (ID: %s)...\n", game_id);
    printf("Done!\n\n");
}

// Menus for CLI --------------------------------------------------------------

/**
 * Sub-menu to add a game to the collection.
 */
void menu_add_game(sqlite3 *db)
{
    char input_buf[256];

    printf("Enter title of game to add: ");
    if (get_input_str(input_buf, sizeof(input_buf)))
        die_db("menu_add_game error getting user input", db);

    printf("\n\nYou entered: \"%s\". Checking if exists in game_data...\n\n", input_buf);

    char command[128 + sizeof(input_buf)];
    snprintf(command, sizeof(command), "SELECT game_id "
                                       "FROM game_data "
                                       "WHERE title=\"%s\";", input_buf);

    // TODO: Get whole row to fill in placeholder text
    char game_id[8];
    int rc = sqlite3_exec(db, command, get_one_field, game_id, db_err);
    if (rc) die_db("menu_add_game failed to run command", db);

    if (strlen(game_id) == 0) {
        printf("Looks like the database doesn't have that game!\nBack to main menu...\n");
        return;
    }

    // Placeholder text
    printf("Game found! Here's the info:\n"
           "|----------------------------------|\n"
           "|  Title: Zelda: Ocarina of Time   |\n"
           "|  Release Year: 1998              |\n"
           "|  Developer: Nintendo             |\n"
           "|  Publisher: Nintendo             |\n"
           "|  Genre: Adventure                |\n"
           "|  Score: 10.0 / 10.0              |\n"
           "|----------------------------------|\n\n");

    printf("Add to collection?\n(y/n) > ");

    char option = get_input_char();
    printf("\n");
    if (option == 'y')
        add_to_collection(db, game_id);
    else
        printf("Back to main menu...\n\n");
}

/**
 * Sub-menu for finding and deleting a game from the collection
 */
void menu_delete_game(sqlite3 *db)
{
    char input_buf[256];

    printf("Enter title of game to delete: ");
    if (get_input_str(input_buf, sizeof(input_buf)))
        die_db("menu_delete_game error getting user input", db);

    printf("\n\nYou entered: \"%s\". Checking if exists in collection...\n\n", input_buf);

    // Placeholder text
    printf("Game found! Here's the info:\n"
           "|----------------------------------|\n"
           "|  Title: Zelda: Ocarina of Time   |\n"
           "|  Release Year: 1998              |\n"
           "|  Developer: Nintendo             |\n"
           "|  Publisher: Nintendo             |\n"
           "|  Genre: Adventure                |\n"
           "|  Score: 10.0 / 10.0              |\n"
           "|----------------------------------|\n\n");

    printf("Are you sure you want to delete this from your collection?\n(y/n) > ");

    char option = get_input_char();
    printf("\n");
    if (option == 'y')
        delete_from_collection(db, "387");
    else
        printf("Back to main menu...\n\n");
}

int main(void)
{
    sqlite3 *db;
    int rc;
    char option = '0';

    printf(
        "\x1b[32m" // set terminal to green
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
        "\x1b[0m" // set terminal to normal color

        "Welcome! The program lets you keep track of your Nintendo 64 game collection\n"
        "via an interactive command-line interface.\n\n"
        "Interact with the database via the given options.\n\n"
        );

    rc = sqlite3_open("./game_database.db", &db);
    if (rc) die_db("Couldn't open database", db);

    // Main Menu
    while (option != '5') {
        printf("|---------------------------------------|\n"
               "|               Main Menu               |\n"
               "|---------------------------------------|\n"
               "|Choose an option:                      |\n"
               "|(1) Display current collection         |\n"
               "|(2) Add a game to the collection       |\n"
               "|(3) Delete a game from your collection |\n"
               "|(4) Create or reset the database.      |\n"
               "|(5) Exit program                       |\n"
               "|---------------------------------------|\n"
               //"(x) Update a game's details in the collection (not implemented)\n"
               "> ");

        option = get_input_char();
        printf("\n");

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
            printf("bad input! Try again\n\n");
            break;
        }
    }
    sqlite3_close(db);
    return 0;
}
