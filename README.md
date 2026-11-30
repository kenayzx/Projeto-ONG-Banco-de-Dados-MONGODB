# Sistema de adoção em C + MongoDB

O programa conecta ao banco `ong` e permite cadastrar, listar, filtrar, alterar e excluir animais, pessoas e funcionários. Também registra e lista adoções, doações e resgates.

## Requisitos

- Compilador C (GCC ou Clang).
- MongoDB C Driver (`libmongoc` e `libbson`): [instalação oficial](https://www.mongodb.com/docs/languages/c/c-driver/current/).
- MongoDB local ou Atlas acessível pela rede.

## Configurar a conexão

Crie um arquivo `.env` na pasta do projeto com a URI do cluster. No Atlas, copie-a em **Connect → Compass** ou **Connect → Drivers** e substitua o marcador da senha pela senha do usuário do banco.

```text
MONGODB_URI=mongodb+srv://USUARIO:SENHA@SEU-CLUSTER.mongodb.net/?retryWrites=true&w=majority
```

Não publique nem envie essa URI. Se usar Git, adicione `.env` ao arquivo `.gitignore`. O programa também aceita `MONGODB_URI` como variável de ambiente se não encontrar o `.env`.

## Compilar

Em sistemas com `pkg-config`:

```sh
cc adocao.c -o adocao $(pkg-config --cflags --libs libmongoc-1.0)
```

No Windows, instale o driver pelo método recomendado na documentação oficial. Configure o projeto no Visual Studio com os diretórios de include e bibliotecas do `libmongoc`/`libbson`, ou use um ambiente que ofereça `pkg-config` (como MSYS2) e o comando equivalente acima.

Se estiver usando CMake com MSVC, inclua no `CMakeLists.txt`:

```cmake
if(MSVC)
    target_compile_options(adocao PRIVATE /utf-8)
endif()
```

Isso faz o MSVC ler as strings acentuadas do código-fonte como UTF-8. No Windows, o programa também configura entrada e saída do console em UTF-8. A tela é limpa entre as opções; as mensagens ficam visíveis até você pressionar Enter.

## Executar

```sh
./adocao
```

No Windows, execute o `.exe` gerado no mesmo terminal em que definiu `MONGODB_URI`.

Para registrar adoção, o programa pede os ObjectIds existentes do animal, da pessoa e do funcionário. Os IDs aparecem nas listagens e têm 24 caracteres. O animal precisa ter status exatamente `Disponível`; após gravar a adoção, o programa atualiza o status para `Adotado`.

Ao excluir um animal, pessoa ou funcionário, o programa verifica se há adoções, doações ou resgates ligados ao cadastro e bloqueia a exclusão quando necessário. Excluir uma adoção restaura o status do animal para `Disponível`.

As datas são digitadas como `AAAA-MM-DD` e gravadas como BSON Date em UTC à meia-noite. O cadastro usa dados pessoais como CPF e endereço; pratique com dados fictícios.
