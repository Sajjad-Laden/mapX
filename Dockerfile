# --- build stage -------------------------------------------------------------
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ca-certificates git && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
      -DMAPX_BUILD_TESTS=OFF -DMAPX_BUILD_BENCH=OFF -DMAPX_BUILD_IMPORTER=OFF \
 && cmake --build build --target mapx_server -j"$(nproc)"

# --- runtime stage -----------------------------------------------------------
FROM debian:bookworm-slim
RUN useradd --system --uid 10001 --no-create-home mapx
WORKDIR /app
COPY --from=build /src/build/bin/mapx_server ./mapx_server
COPY frontend ./frontend
COPY config ./config
COPY data ./data
ENV MAPX_HOST=0.0.0.0 \
    MAPX_PORT=8080 \
    MAPX_GRAPH_FILE=data/processed/dhaka.mxg \
    MAPX_FRONTEND_DIR=frontend \
    MAPX_CONFIG_DIR=config
EXPOSE 8080
USER mapx
CMD ["./mapx_server"]
