FROM ubuntu:22.04
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates libicu70 libssl3 && rm -rf /var/lib/apt/lists/* \
    && groupadd --gid 10001 ue && useradd --uid 10001 --gid 10001 --create-home ue
WORKDIR /srv/game
COPY --chown=10001:10001 deploy/artifact/LinuxServer/ ./
RUN test -f BoardPrediction/Binaries/Linux/BoardPredictionServer \
    && chmod +x BoardPrediction/Binaries/Linux/BoardPredictionServer
USER 10001:10001
EXPOSE 7777/udp
ENTRYPOINT ["./BoardPrediction/Binaries/Linux/BoardPredictionServer"]
CMD ["/Game/ThirdPerson/Lvl_ThirdPerson", "-port=7777", "-log", "-stdout", "-FullStdOutLogOutput", "-nullrhi", "-unattended"]
