FROM alpine:latest
RUN apk add --no-cache openssh \
    && ssh-keygen -A \
    && echo "root:password123" | chpasswd \
    && sed -i 's/#PermitRootLogin.*/PermitRootLogin yes/' /etc/ssh/sshd_config
EXPOSE 22
CMD ["/usr/sbin/sshd", "-D"]