Most host tools are forbidden to use, see:
https://android.googlesource.com/platform/build/+/master/Changes.md#PATH_Tools


The tools which are whitelisted and which are forbidden, can refers at:
build/soong/ui/build/paths/config.go


For the host build tools we need for build kernel, android already provide, setup
a link to these tools is enough, they're:

** make -> prebuilts/build-tools/linux-x86/bin/make
** ar -> prebuilts/gcc/linux-x86/host/x86_64-linux-glibc2.17-4.8/bin/x86_64-linux-ar
** cc -> prebuilts/gcc/linux-x86/host/x86_64-linux-glibc2.17-4.8/bin/x86_64-linux-gcc
** g++ -> prebuilts/gcc/linux-x86/host/x86_64-linux-glibc2.17-4.8/bin/x86_64-linux-g++
** gcc -> prebuilts/gcc/linux-x86/host/x86_64-linux-glibc2.17-4.8/bin/x86_64-linux-gcc
** ld -> prebuilts/gcc/linux-x86/host/x86_64-linux-glibc2.17-4.8/bin/x86_64-linux-ld
** strings -> prebuilts/gcc/linux-x86/host/x86_64-linux-glibc2.17-4.8/bin/x86_64-linux-strings


Some tools for build vendor modules, android also provide:

** ifconfig -> prebuilts/build-tools/linux-x86/bin/toybox
** cksum -> prebuilts/build-tools/linux-x86/bin/toybox

Some tools need for pack image and flashall.zip, but android does not provide, but
these tools very simply, only depends on c library, we simply copy them here:

** zipnote
** mkimage

There's a heavy tool: perl, is used for build kernel, we does provide a whole copy(it depends on
many other libary), still use the one provide by host PC. to workaround the path check, need add
the tool to AML_HOST_COMPAT_TOOL in BoardConfig.mk and  setup a link to out/soong/host/linux-x86/bin:

** perl -> out/soong/host/linux-x86/bin/perl (binary is the same as `which perl`)
