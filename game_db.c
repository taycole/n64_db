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
#include <sqlite3.h>

// ------------ reference for wrapper function --------
// int sqlite3_exec(
//   sqlite3*,                                  /* An open database */
//   const char *sql,                           /* SQL to be evaluated */
//   int (*callback)(void*,int,char**,char**),  /* Callback function */
//   void *,                                    /* 1st argument to callback */
//   char **errmsg                              /* Error msg written here */
// );


// Globals --------------------------------------------------------------------
char **db_err; // For SQLite3's errmsg

// Helper functions -----------------------------------------------------------

/**
 * Helper function for error handling. Closes database before exiting.
 */
void die_db(const char *msg, sqlite3 *db)
{
    perror(msg);
    sqlite3_close(db);
    exit(1);
}

/**
 * Gets user input and returns the first char as the chosen option.
 */
char get_input_char(void)
{
    char input_buf[255];
    char option;

    fflush(stdout);

    if (fgets(input_buf, sizeof(input_buf), stdin) == NULL)
        return '!';  // bad input

    sscanf(input_buf, "%c", &option);
    return option;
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
        printf("RESETTING DATABASE!!\n\n");
        int rc = sqlite3_exec(db, command, NULL, NULL, db_err);
        if (rc) die_db("sqlite3_exec in reset_database", db);

        // Load data from csv with a shell command for now
        system("sqlite3 game_database.db \".import --csv --skip 1 game_data.csv game_data\"");
    } else {
        printf("Backtracking, no reset\n\n");
    }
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
        "███  ██ ▄██▀▀▀ ██  ██    ▄████   ▄▄▄  ▄▄   ▄▄ ▄▄▄▄▄   ████▄   ▄▄▄ ▄▄▄▄▄▄ ▄▄▄  ▄▄▄▄   ▄▄▄   ▄▄▄▄ ▄▄▄▄▄\n"
        "██ ▀▄██ ██▄▄▄  ▀█████   ██  ▄▄▄ ██▀██ ██▀▄▀██ ██▄▄    ██  ██ ██▀██  ██  ██▀██ ██▄██ ██▀██ ███▄▄ ██▄▄\n"
        "██   ██ ▀█▄▄█▀     ██    ▀███▀  ██▀██ ██   ██ ██▄▄▄   ████▀  ██▀██  ██  ██▀██ ██▄█▀ ██▀██ ▄▄██▀ ██▄▄▄\n\n"
        "\x1b[0m" // set terminal to normal color

        "Welcome! Interact with the database via the given options.\n\n"
        );

    rc = sqlite3_open("./game_database.db", &db);
    if (rc) die_db("Couldn't open database", db);

    // Main Menu
    while (option != '5') {
        printf("Choose an option:\n"
            "(1) Browse current collection\n"
            "(2) Add a game to the collection\n"
            "(3) Update a game's details in the collection (not implemented)\n"
            "(4) Create or reset the database according to the DDL.\n"
            "(5) Exit program\n"
            "> ");

        option = get_input_char();
        printf("\n");

        switch(option) {
        case '1':
            break;
        case '2':
            break;
        case '3':
            printf("not yet implemented sorry.\n\n");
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
