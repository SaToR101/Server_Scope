FROM gcc:15 AS build
WORKDIR /src
COPY game.h duel.h network.h server.h server.cpp test_online.cpp ./
RUN g++ -std=c++17 -O2 -ffast-math test_online.cpp -o /tmp/test-online \
    && /tmp/test-online \
    && g++ -std=c++17 -O3 -ffast-math -static -s server.cpp -o /scope-server

FROM scratch
COPY --from=build /scope-server /scope-server
USER 65534:65534
EXPOSE 29741/udp
ENTRYPOINT ["/scope-server"]
