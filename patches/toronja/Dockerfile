FROM ounce-devkit
COPY *.zst /tmp/pkg/
RUN cd /tmp/pkg && dkp-pacman -U --noconfirm *.pkg.tar.zst && dkp-pacman -Q libounce ouncevk libkaihen | tee /opt/devkitpro/ounce-versions.txt && rm -rf /tmp/pkg
