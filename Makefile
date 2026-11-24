game_db: game_db.c
	gcc -std=gnu99 -Wall -Werror game_db.c cJSON.c libbase64.o -lsqlite3 -lcurl -o game_db
