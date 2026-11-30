#include <bson/bson.h>
#include <mongoc/mongoc.h>
#include <ctype.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define DB_NAME "ong"
#define INPUT_SIZE 512
#define URI_SIZE 8192

static char* trim_whitespace(char* text) {
    char* end;
    while (isspace((unsigned char)*text)) text++;
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
    return text;
}

static const char* load_mongodb_uri(void) {
    static char uri[URI_SIZE];
    char line[URI_SIZE];
    FILE* file = fopen(".env", "r");

    if (file) {
        while (fgets(line, sizeof line, file)) {
            char* entry = trim_whitespace(line);
            char* separator;
            char* value;
            size_t length;

            if (*entry == '\0' || *entry == '#') continue;
            separator = strchr(entry, '=');
            if (!separator) continue;
            *separator = '\0';
            if (strcmp(trim_whitespace(entry), "MONGODB_URI") != 0) continue;

            value = trim_whitespace(separator + 1);
            length = strlen(value);
            if (length >= 2 &&
                ((value[0] == '"' && value[length - 1] == '"') ||
                    (value[0] == '\'' && value[length - 1] == '\''))) {
                value[length - 1] = '\0';
                value++;
            }
            length = strlen(value);
            if (length > 0 && length < sizeof uri) {
                memcpy(uri, value, length + 1);
                fclose(file);
                return uri;
            }
            if (length >= sizeof uri) {
                fclose(file);
                return NULL;
            }
        }
        fclose(file);
    }

    /* Allow an environment variable when no usable value exists in .env. */
    {
        const char* environment_uri = getenv("MONGODB_URI");
        if (environment_uri && environment_uri[0]) return environment_uri;
    }
    return NULL;
}

static void setup_console(void) {
#ifdef _WIN32
    setlocale(LC_ALL, ".UTF8");
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
#else
    setlocale(LC_ALL, "");
#endif
}

static void clear_screen(void) {
    fflush(stdout);
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

static void pause_for_enter(void) {
    int character;
    printf("\nPressione Enter para voltar ao menu...");
    fflush(stdout);
    do {
        character = getchar();
    } while (character != '\n' && character != EOF);
}

static void read_text(const char* prompt, char* buffer, size_t size) {
    for (;;) {
        printf("%s", prompt);
        if (!fgets(buffer, (int)size, stdin)) {
            buffer[0] = '\0';
            return;
        }
        buffer[strcspn(buffer, "\r\n")] = '\0';
        if (buffer[0] != '\0') return;
        puts("Este campo não pode ficar vazio.");
    }
}

static int read_int(const char* prompt, int min, int max) {
    char buffer[INPUT_SIZE], * end;
    long value;
    for (;;) {
        read_text(prompt, buffer, sizeof buffer);
        value = strtol(buffer, &end, 10);
        while (isspace((unsigned char)*end)) end++;
        if (end != buffer && *end == '\0' && value >= min && value <= max)
            return (int)value;
        printf("Digite um número entre %d e %d.\n", min, max);
    }
}

static int read_yes_no(const char* prompt) {
    char answer[INPUT_SIZE];
    for (;;) {
        read_text(prompt, answer, sizeof answer);
        if (tolower((unsigned char)answer[0]) == 's') return 1;
        if (tolower((unsigned char)answer[0]) == 'n') return 0;
        puts("Responda com s ou n.");
    }
}

static int leap_year(int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static int read_date_ms(const char* prompt, int64_t* milliseconds) {
    char text[INPUT_SIZE], extra;
    int year, month, day, days_in_month;
    struct tm value;
    time_t seconds;
    static const int month_days[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    for (;;) {
        read_text(prompt, text, sizeof text);
        if (sscanf(text, "%d-%d-%d%c", &year, &month, &day, &extra) != 3 ||
            month < 1 || month > 12) {
            puts("Use o formato AAAA-MM-DD, por exemplo 2024-08-20.");
            continue;
        }
        days_in_month = month_days[month - 1] + (month == 2 && leap_year(year));
        if (day < 1 || day > days_in_month) {
            puts("Essa data não é válida.");
            continue;
        }
        memset(&value, 0, sizeof value);
        value.tm_year = year - 1900;
        value.tm_mon = month - 1;
        value.tm_mday = day;
#ifdef _WIN32
        seconds = _mkgmtime(&value);
#else
        seconds = timegm(&value);
#endif
        * milliseconds = (int64_t)seconds * 1000;
        return 1;
    }
}

static bson_t* find_by_id(mongoc_collection_t* collection, const bson_oid_t* oid) {
    bson_t filter = BSON_INITIALIZER;
    mongoc_cursor_t* cursor;
    const bson_t* found;
    bson_t* copy = NULL;
    BSON_APPEND_OID(&filter, "_id", oid);
    cursor = mongoc_collection_find_with_opts(collection, &filter, NULL, NULL);
    if (mongoc_cursor_next(cursor, &found)) copy = bson_copy(found);
    mongoc_cursor_destroy(cursor);
    bson_destroy(&filter);
    return copy;
}

static int read_oid(const char* prompt, bson_oid_t* oid) {
    char text[INPUT_SIZE];
    for (;;) {
        read_text(prompt, text, sizeof text);
        if (strlen(text) == 24 && bson_oid_is_valid(text, 24)) {
            bson_oid_init_from_string(oid, text);
            return 1;
        }
        puts("ID inválido. Copie o ObjectId de 24 caracteres exibido no Compass.");
    }
}

static int save_document(mongoc_collection_t* collection, const bson_t* document) {
    bson_error_t error;
    if (mongoc_collection_insert_one(collection, document, NULL, NULL, &error)) {
        puts("Documento salvo com sucesso.");
        return 1;
    }
    printf("Erro ao salvar: %s\n", error.message);
    return 0;
}

static void print_collection(mongoc_collection_t* collection) {
    bson_t filter = BSON_INITIALIZER;
    mongoc_cursor_t* cursor = mongoc_collection_find_with_opts(collection, &filter, NULL, NULL);
    const bson_t* document;
    bson_error_t error;
    int found = 0;
    while (mongoc_cursor_next(cursor, &document)) {
        size_t length;
        char* json = bson_as_relaxed_extended_json(document, &length);
        if (json) {
            puts(json);
            bson_free(json);
        }
        found = 1;
    }
    if (mongoc_cursor_error(cursor, &error)) printf("Erro na consulta: %s\n", error.message);
    else if (!found) puts("Nenhum registro encontrado.");
    mongoc_cursor_destroy(cursor);
    bson_destroy(&filter);
}

static void create_animal(mongoc_collection_t* animals) {
    char nome[INPUT_SIZE], especie[INPUT_SIZE], raca[INPUT_SIZE];
    char sexo[INPUT_SIZE], porte[INPUT_SIZE], status[INPUT_SIZE];
    char temperamento[INPUT_SIZE], descricao[INPUT_SIZE];
    int64_t nascimento;
    bson_t doc = BSON_INITIALIZER, caracteristicas;
    read_text("Nome: ", nome, sizeof nome);
    read_text("Espécie: ", especie, sizeof especie);
    read_text("Raça: ", raca, sizeof raca);
    read_text("Sexo: ", sexo, sizeof sexo);
    read_date_ms("Data de nascimento (AAAA-MM-DD): ", &nascimento);
    read_text("Porte: ", porte, sizeof porte);
    read_text("Status (ex.: Disponível): ", status, sizeof status);
    read_text("Temperamento: ", temperamento, sizeof temperamento);
    read_text("Descrição: ", descricao, sizeof descricao);
    BSON_APPEND_UTF8(&doc, "nome", nome);
    BSON_APPEND_UTF8(&doc, "especie", especie);
    BSON_APPEND_UTF8(&doc, "raca", raca);
    BSON_APPEND_UTF8(&doc, "sexo", sexo);
    BSON_APPEND_DATE_TIME(&doc, "data_nascimento", nascimento);
    BSON_APPEND_UTF8(&doc, "porte", porte);
    BSON_APPEND_UTF8(&doc, "status", status);
    BSON_APPEND_DOCUMENT_BEGIN(&doc, "caracteristicas", &caracteristicas);
    BSON_APPEND_BOOL(&caracteristicas, "castrado", read_yes_no("Castrado? (s/n): "));
    BSON_APPEND_BOOL(&caracteristicas, "vacinado", read_yes_no("Vacinado? (s/n): "));
    BSON_APPEND_UTF8(&caracteristicas, "temperamento", temperamento);
    BSON_APPEND_UTF8(&caracteristicas, "descricao", descricao);
    bson_append_document_end(&doc, &caracteristicas);
    save_document(animals, &doc);
    bson_destroy(&doc);
}

static void create_person(mongoc_collection_t* people) {
    char nome[INPUT_SIZE], cpf[INPUT_SIZE], telefone[INPUT_SIZE];
    char email[INPUT_SIZE], endereco[INPUT_SIZE], tipo[INPUT_SIZE];
    bson_t doc = BSON_INITIALIZER;
    read_text("Nome: ", nome, sizeof nome);
    read_text("CPF: ", cpf, sizeof cpf);
    read_text("Telefone: ", telefone, sizeof telefone);
    read_text("E-mail: ", email, sizeof email);
    read_text("Endereço: ", endereco, sizeof endereco);
    read_text("Tipo (Adotante/Doador): ", tipo, sizeof tipo);
    BSON_APPEND_UTF8(&doc, "nome", nome);
    BSON_APPEND_UTF8(&doc, "cpf", cpf);
    BSON_APPEND_UTF8(&doc, "telefone", telefone);
    BSON_APPEND_UTF8(&doc, "email", email);
    BSON_APPEND_UTF8(&doc, "endereco", endereco);
    BSON_APPEND_UTF8(&doc, "tipo_pessoa", tipo);
    save_document(people, &doc);
    bson_destroy(&doc);
}

static void create_employee(mongoc_collection_t* employees) {
    char nome[INPUT_SIZE], cpf[INPUT_SIZE], telefone[INPUT_SIZE];
    char email[INPUT_SIZE], cargo[INPUT_SIZE];
    bson_t doc = BSON_INITIALIZER;
    read_text("Nome: ", nome, sizeof nome);
    read_text("CPF: ", cpf, sizeof cpf);
    read_text("Telefone: ", telefone, sizeof telefone);
    read_text("E-mail: ", email, sizeof email);
    read_text("Cargo: ", cargo, sizeof cargo);
    BSON_APPEND_UTF8(&doc, "nome", nome);
    BSON_APPEND_UTF8(&doc, "cpf", cpf);
    BSON_APPEND_UTF8(&doc, "telefone", telefone);
    BSON_APPEND_UTF8(&doc, "email", email);
    BSON_APPEND_UTF8(&doc, "cargo", cargo);
    save_document(employees, &doc);
    bson_destroy(&doc);
}

static void append_if_string(bson_t* target, const char* key, const bson_t* source) {
    bson_iter_t iter;
    if (bson_iter_init_find(&iter, source, key) && BSON_ITER_HOLDS_UTF8(&iter))
        BSON_APPEND_UTF8(target, key, bson_iter_utf8(&iter, NULL));
}

static void create_adoption(mongoc_collection_t* animals, mongoc_collection_t* people,
    mongoc_collection_t* employees, mongoc_collection_t* adoptions) {
    bson_oid_t animal_id, person_id, employee_id;
    bson_t* animal, * person, * employee;
    bson_t adoption = BSON_INITIALIZER, adopted_person;
    bson_t filter = BSON_INITIALIZER, update = BSON_INITIALIZER, set = BSON_INITIALIZER;
    bson_error_t error;
    int64_t date_ms;
    char observations[INPUT_SIZE];
    bson_iter_t status_iter;
    const char* status;

    read_oid("ObjectId do animal: ", &animal_id);
    read_oid("ObjectId da pessoa adotante: ", &person_id);
    read_oid("ObjectId do funcionário: ", &employee_id);
    animal = find_by_id(animals, &animal_id);
    person = find_by_id(people, &person_id);
    employee = find_by_id(employees, &employee_id);
    if (!animal || !person || !employee) {
        puts("Não encontrei um dos IDs nas collections animais, pessoas ou funcionarios.");
        goto done;
    }
    if (!bson_iter_init_find(&status_iter, animal, "status") || !BSON_ITER_HOLDS_UTF8(&status_iter)) {
        puts("O animal não tem um campo status válido.");
        goto done;
    }
    status = bson_iter_utf8(&status_iter, NULL);
    if (strcmp(status, "Disponível") != 0) {
        printf("Este animal está com status '%s' e não pode ser adotado por este fluxo.\n", status);
        goto done;
    }
    read_date_ms("Data da adoção (AAAA-MM-DD): ", &date_ms);
    read_text("Observações: ", observations, sizeof observations);

    BSON_APPEND_OID(&adoption, "animal_id", &animal_id);
    BSON_APPEND_OID(&adoption, "pessoa_id", &person_id);
    BSON_APPEND_OID(&adoption, "funcionario_id", &employee_id);
    BSON_APPEND_DATE_TIME(&adoption, "data_adocao", date_ms);
    BSON_APPEND_UTF8(&adoption, "status", "Concluída");
    BSON_APPEND_UTF8(&adoption, "observacoes", observations);
    BSON_APPEND_DOCUMENT_BEGIN(&adoption, "adotante", &adopted_person);
    append_if_string(&adopted_person, "nome", person);
    append_if_string(&adopted_person, "cpf", person);
    append_if_string(&adopted_person, "telefone", person);
    append_if_string(&adopted_person, "email", person);
    append_if_string(&adopted_person, "endereco", person);
    bson_append_document_end(&adoption, &adopted_person);

    if (mongoc_collection_insert_one(adoptions, &adoption, NULL, NULL, &error)) {
        BSON_APPEND_OID(&filter, "_id", &animal_id);
        BSON_APPEND_DOCUMENT_BEGIN(&update, "$set", &set);
        BSON_APPEND_UTF8(&set, "status", "Adotado");
        bson_append_document_end(&update, &set);
        if (mongoc_collection_update_one(animals, &filter, &update, NULL, NULL, &error))
            puts("Adoção registrada e status do animal atualizado.");
        else
            printf("A adoção foi salva, mas não consegui atualizar o status do animal: %s\n", error.message);
    }
    else {
        printf("Erro ao registrar adoção: %s\n", error.message);
    }
done:
    if (animal) bson_destroy(animal);
    if (person) bson_destroy(person);
    if (employee) bson_destroy(employee);
    bson_destroy(&adoption);
    bson_destroy(&filter);
    bson_destroy(&update);
}

static void create_donation(mongoc_collection_t* animals, mongoc_collection_t* people,
    mongoc_collection_t* donations) {
    bson_oid_t animal_id, person_id;
    bson_t* animal, * person, doc = BSON_INITIALIZER;
    int64_t date_ms;
    char reason[INPUT_SIZE], observations[INPUT_SIZE];
    read_oid("ObjectId do animal: ", &animal_id);
    read_oid("ObjectId da pessoa doadora: ", &person_id);
    animal = find_by_id(animals, &animal_id);
    person = find_by_id(people, &person_id);
    if (!animal || !person) {
        puts("Animal ou pessoa não encontrados.");
        goto done;
    }
    read_date_ms("Data da doação (AAAA-MM-DD): ", &date_ms);
    read_text("Motivo: ", reason, sizeof reason);
    read_text("Observações: ", observations, sizeof observations);
    BSON_APPEND_OID(&doc, "animal_id", &animal_id);
    BSON_APPEND_OID(&doc, "pessoa_id", &person_id);
    BSON_APPEND_DATE_TIME(&doc, "data_doacao", date_ms);
    BSON_APPEND_UTF8(&doc, "motivo", reason);
    BSON_APPEND_UTF8(&doc, "observacoes", observations);
    save_document(donations, &doc);
done:
    if (animal) bson_destroy(animal);
    if (person) bson_destroy(person);
    bson_destroy(&doc);
}

static void create_rescue(mongoc_collection_t* animals, mongoc_collection_t* employees,
    mongoc_collection_t* rescues) {
    bson_oid_t animal_id, employee_id;
    bson_t* animal, * employee, doc = BSON_INITIALIZER;
    int64_t date_ms;
    char location[INPUT_SIZE], observations[INPUT_SIZE];
    read_oid("ObjectId do animal: ", &animal_id);
    read_oid("ObjectId do funcionário: ", &employee_id);
    animal = find_by_id(animals, &animal_id);
    employee = find_by_id(employees, &employee_id);
    if (!animal || !employee) {
        puts("Animal ou funcionário não encontrados.");
        goto done;
    }
    read_date_ms("Data do resgate (AAAA-MM-DD): ", &date_ms);
    read_text("Local do resgate: ", location, sizeof location);
    read_text("Observações: ", observations, sizeof observations);
    BSON_APPEND_OID(&doc, "animal_id", &animal_id);
    BSON_APPEND_OID(&doc, "funcionario_id", &employee_id);
    BSON_APPEND_DATE_TIME(&doc, "data_resgate", date_ms);
    BSON_APPEND_UTF8(&doc, "local_resgate", location);
    BSON_APPEND_UTF8(&doc, "observacoes", observations);
    save_document(rescues, &doc);
done:
    if (animal) bson_destroy(animal);
    if (employee) bson_destroy(employee);
    bson_destroy(&doc);
}

static void print_menu(void) {
    puts("\n=== Sistema de Adoção de Animais ===");
    puts("1. Cadastrar animal");
    puts("2. Listar animais");
    puts("3. Cadastrar pessoa");
    puts("4. Listar pessoas");
    puts("5. Cadastrar funcionário");
    puts("6. Listar funcionários");
    puts("7. Registrar adoção");
    puts("8. Listar adoções");
    puts("9. Registrar doação de animal");
    puts("10. Registrar resgate");
    puts("0. Sair");
}

int main(void) {
    const char* uri_string;
    mongoc_uri_t* uri;
    mongoc_client_t* client;
    mongoc_database_t* database;
    mongoc_collection_t* animals, * people, * employees, * adoptions, * donations, * rescues;
    bson_t ping = BSON_INITIALIZER, ping_reply = BSON_INITIALIZER;
    bson_error_t error;
    int choice;

    setup_console();
    uri_string = load_mongodb_uri();
    if (!uri_string || !uri_string[0]) {
        puts("Não encontrei MONGODB_URI. Crie um arquivo .env com a URI do MongoDB.");
        return EXIT_FAILURE;
    }
    mongoc_init();
    uri = mongoc_uri_new(uri_string);
    if (!uri) {
        puts("A URI do MongoDB não é válida.");
        mongoc_cleanup();
        return EXIT_FAILURE;
    }
    client = mongoc_client_new_from_uri(uri);
    mongoc_uri_destroy(uri);
    if (!client) {
        puts("Não foi possível criar o cliente MongoDB.");
        mongoc_cleanup();
        return EXIT_FAILURE;
    }
    mongoc_client_set_appname(client, "AdocaoAnimaisC");
    BSON_APPEND_INT32(&ping, "ping", 1);
    if (!mongoc_client_command_simple(client, "admin", &ping, NULL, &ping_reply, &error)) {
        printf("Não foi possível conectar ao MongoDB: %s\n", error.message);
        bson_destroy(&ping);
        bson_destroy(&ping_reply);
        mongoc_client_destroy(client);
        mongoc_cleanup();
        return EXIT_FAILURE;
    }
    bson_destroy(&ping);
    bson_destroy(&ping_reply);
    database = mongoc_client_get_database(client, DB_NAME);
    animals = mongoc_client_get_collection(client, DB_NAME, "animais");
    people = mongoc_client_get_collection(client, DB_NAME, "pessoas");
    employees = mongoc_client_get_collection(client, DB_NAME, "funcionarios");
    adoptions = mongoc_client_get_collection(client, DB_NAME, "adocoes");
    donations = mongoc_client_get_collection(client, DB_NAME, "doacoes");
    rescues = mongoc_client_get_collection(client, DB_NAME, "resgates");

    do {
        clear_screen();
        print_menu();
        choice = read_int("Escolha: ", 0, 10);
        clear_screen();
        switch (choice) {
        case 1: create_animal(animals); break;
        case 2: print_collection(animals); break;
        case 3: create_person(people); break;
        case 4: print_collection(people); break;
        case 5: create_employee(employees); break;
        case 6: print_collection(employees); break;
        case 7: create_adoption(animals, people, employees, adoptions); break;
        case 8: print_collection(adoptions); break;
        case 9: create_donation(animals, people, donations); break;
        case 10: create_rescue(animals, employees, rescues); break;
        case 0: puts("Até mais!"); break;
        }
        if (choice != 0) pause_for_enter();
    } while (choice != 0);

    mongoc_collection_destroy(animals);
    mongoc_collection_destroy(people);
    mongoc_collection_destroy(employees);
    mongoc_collection_destroy(adoptions);
    mongoc_collection_destroy(donations);
    mongoc_collection_destroy(rescues);
    mongoc_database_destroy(database);
    mongoc_client_destroy(client);
    mongoc_cleanup();
    return EXIT_SUCCESS;
}
