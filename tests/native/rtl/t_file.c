/* The file calls, on scratch files in the current directory. */
#include "rtltest.h"

static char buf[300];
static char big[70];

static void result(const char *what, I32 value)
{
    out_s(what);
    out_value("", value);
    if (value == -1) out_value("errno", errno);
    out_nl();
}

static void content(const char *name)
{
    int fd;
    U16 n;
    fd = open(name, O_RDONLY | O_BINARY);
    result("content.open", fd);
    if (fd == -1) return;
    result("length", filelength(fd));
    memset(buf, '.', sizeof buf);
    n = read(fd, buf, sizeof buf);
    result("content.read", n);
    out_bytes(buf, n > 80 ? 80 : n);
    out_nl();
    close(fd);
}

int main(void)
{
    int fd, other, i, count;
    static int many[40];
    static char name[16];

    for (i = 0; i < 26; i++) big[i] = (char)('a' + i);
    unlink("SCRATCH.DAT");
    result("open missing", open("SCRATCH.DAT", O_RDONLY | O_BINARY, S_IREAD));
    result("open missing rw", open("SCRATCH.DAT", O_RDWR | O_BINARY));
    result("unlink missing", unlink("SCRATCH.DAT"));
    result("close bad", close(19));
    result("close bad", close(-1));
    result("read bad", (I16)read(17, buf, 4));
    result("write bad", (I16)write(17, buf, 4));
    result("lseek bad", lseek(17, 0L, 0));
    result("filelength bad", filelength(17));
    result("chsize bad", chsize(17, 0L));

    fd = open("scratch.dat", O_WRONLY | O_CREAT | O_TRUNC | O_BINARY,
              S_IREAD | S_IWRITE);
    result("create", fd);
    result("length", filelength(fd));
    result("write 0", write(fd, big, 0));
    result("write ffff", (I16)write(fd, big, 0xffffU));
    result("length", filelength(fd));
    result("write 26", write(fd, big, 26));
    result("tell", lseek(fd, 0L, 1));
    result("read wronly", (I16)read(fd, buf, 4));
    result("seek past", lseek(fd, 40L, 0));
    result("length", filelength(fd));
    result("write 3", write(fd, "XYZ", 3));
    result("length", filelength(fd));
    result("seek end", lseek(fd, -2L, 2));
    result("write 4", write(fd, "1234", 4));
    result("seek cur", lseek(fd, -30L, 1));
    result("seek before", lseek(fd, -100L, 0));
    result("close", close(fd));
    result("close twice", close(fd));
    content("SCRATCH.DAT");

    fd = open("Scratch.Dat", O_RDONLY | O_BINARY, S_IREAD);
    result("reopen", fd);
    result("write rdonly", (I16)write(fd, big, 3));
    result("read 0", read(fd, buf, 0));
    result("read ffff", (I16)read(fd, buf, 0xffffU));
    result("tell", lseek(fd, 0L, 1));
    result("read 10", read(fd, buf, 10));
    out_bytes(buf, 10);
    out_nl();
    result("seek 40", lseek(fd, 40L, 0));
    result("read over end", read(fd, buf, 200));
    result("read at end", read(fd, buf, 200));
    result("seek past", lseek(fd, 1000L, 0));
    result("read past", read(fd, buf, 5));
    result("lseek bad origin", lseek(fd, 0L, 3));
    other = open("scratch.dat", O_RDONLY | O_BINARY);
    result("second handle", other);
    result("its place", lseek(other, 0L, 1));
    close(other);
    result("close", close(fd));

    fd = open("scratch.dat", O_RDWR | O_APPEND | O_BINARY);
    result("append", fd);
    result("tell", lseek(fd, 0L, 1));
    result("seek 0", lseek(fd, 0L, 0));
    result("write 2", write(fd, "++", 2));
    result("tell", lseek(fd, 0L, 1));
    result("seek 5", lseek(fd, 5L, 0));
    result("read 4", read(fd, buf, 4));
    out_bytes(buf, 4);
    out_nl();
    close(fd);
    content("scratch.dat");

    fd = open("scratch.dat", O_RDWR | O_BINARY);
    result("rw", fd);
    result("seek 7", lseek(fd, 7L, 0));
    result("shrink", chsize(fd, 10L));
    result("tell", lseek(fd, 0L, 1));
    result("length", filelength(fd));
    result("grow", chsize(fd, 30L));
    result("tell", lseek(fd, 0L, 1));
    result("length", filelength(fd));
    close(fd);
    content("scratch.dat");

    fd = open("scratch.dat", O_WRONLY | O_CREAT | O_TRUNC | O_BINARY,
              S_IREAD | S_IWRITE);
    result("truncate", fd);
    result("length", filelength(fd));
    close(fd);
    fd = open("new.dat", O_RDWR | O_CREAT | O_TRUNC | O_BINARY,
              S_IREAD | S_IWRITE);
    result("create rw", fd);
    result("write 5", write(fd, "hello", 5));
    result("seek 0", lseek(fd, 0L, 0));
    result("read 5", read(fd, buf, 5));
    out_bytes(buf, 5);
    out_nl();
    close(fd);

    count = 0;
    for (i = 0; i < 30; i++) {
        many[count] = open("new.dat", O_RDONLY | O_BINARY);
        if (many[count] == -1) break;
        count++;
    }
    result("opened", count);
    result("first", many[0]);
    result("last", many[count - 1]);
    result("failed", open("new.dat", O_RDONLY | O_BINARY));
    close(many[3]);
    result("freed slot", open("new.dat", O_RDONLY | O_BINARY));
    for (i = 0; i < count; i++) close(many[i]);

    result("disk", getdisk() >= 0);
    result("unlink", unlink("NEW.DAT"));
    result("unlink", unlink("SCRATCH.dat"));
    result("open gone", open("scratch.dat", O_RDONLY | O_BINARY));
    result("cwd short", getcwd(name, 2) != 0);
    result("cwd", getcwd(name, 16) != 0);
    out_str(name + 1);          /* the drive letter differs */
    out_nl();
    return 0;
}
