FROM mwaeckerlin/very-base AS build
RUN $PKG_INSTALL g++
COPY pico-httpd.cxx .
RUN g++ -static -Os -flto=auto -fno-rtti -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,-s -std=c++20 -lpthread -o pico-httpd pico-httpd.cxx
RUN strip -s -R .comment -R .gnu.version --strip-unneeded pico-httpd

FROM mwaeckerlin/scratch AS pico-httpd
ENV CONTAINERNAME="pico-httpd"
ENV ROOT="/app"
COPY --from=build pico-httpd /usr/bin/pico-httpd
ENTRYPOINT [ "/usr/bin/pico-httpd" ]
