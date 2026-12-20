
#include "parser.h"
#include "ast_printer.h"
#include "semantic.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: parser_test <file.mxa>\n");
        return 1;
    }

    FILE* file = fopen(argv[1], "rb");

    if (!file) {
        perror("Cannot open source file");
        return 1;
    }

    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);

    if (size < 0) {
        fclose(file);
        return 1;
    }

    char* source = malloc((size_t)size + 1);

    if (!source) {
        fclose(file);
        return 1;
    }

    size_t count = fread(source, 1, (size_t)size, file);
    fclose(file);

    if (count != (size_t)size) {
        free(source);
        return 1;
    }

    source[count] = '\0';

    Parser parser;
    parser_init(&parser, source);

    AstProgram* program = parser_parse(&parser);

    int result = parser_has_error(&parser) || !program;

    if (!result) {
        printf("\n===== MIXALL PARSER =====\n");
        printf("Parsing successful.\n");
        printf("Parser errors: %zu\n",
               parser_error_count(&parser));

        ast_print_program(program, stdout);

        printf("\n===== MIXALL SEMANTIC ANALYSIS =====\n");

        SemanticAnalyzer analyzer;
        semantic_init(&analyzer, program, stdout);

        bool semantic_ok = semantic_analyze(&analyzer);

        printf("Semantic errors: %zu\n",
               semantic_error_count(&analyzer));

        semantic_destroy(&analyzer);

        if (!semantic_ok) {
            result = 1;
        }
    } else {
        printf("\nParsing failed.\n");
        printf("Parser errors: %zu\n",
               parser_error_count(&parser));
    }

    ast_program_free(program);
    parser_destroy(&parser);
    free(source);

    return result;
}
