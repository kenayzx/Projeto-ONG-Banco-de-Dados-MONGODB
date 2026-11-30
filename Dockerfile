FROM debian:bookworm-slim AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    pkg-config \
    libmongoc-dev \
    libbson-dev \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY main.c .

# Corrige o ponteiro caso ainda não tenha ajustado no arquivo, ou compile direto após corrigir:
# gcc -Wall -Wextra -O2 main.c -o app $(pkg-config --cflags --libs libmongoc-1.0)
RUN gcc -Wall -Wextra -O2 main.c -o app $(pkg-config --cflags --libs libmongoc-1.0)

FROM debian:bookworm-slim AS runtime

ENV DEBIAN_FRONTEND=noninteractive
ENV LANG=C.UTF-8
ENV LC_ALL=C.UTF-8

RUN apt-get update && apt-get install -y --no-install-recommends \
    libmongoc-1.0-0 \
    libbson-1.0-0 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=builder /app/app /app/app

ENTRYPOINT ["/app/app"]