# ビルド済みバイナリだけを入れる。シェルや追加ライブラリは不要。
FROM scratch
COPY sender-static /sender
COPY receiver-static /receiver
CMD ["/receiver", "eth0"]
