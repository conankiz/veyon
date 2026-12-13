# Veyon - Virtual Eye On Networks

[![.github/workflows/build.yml](https://github.com/veyon/veyon/actions/workflows/build.yml/badge.svg?branch=4.5)](https://github.com/veyon/veyon/actions/workflows/build.yml)
[![Latest stable release](https://img.shields.io/github/release/veyon/veyon.svg?maxAge=3600)](https://github.com/veyon/veyon/releases)
[![Overall downloads on Github](https://img.shields.io/github/downloads/veyon/veyon/total.svg?maxAge=3600)](https://github.com/veyon/veyon/releases)
[![Documentation Status](https://readthedocs.org/projects/veyon/badge/?version=latest)](https://docs.veyon.io/)
[![Localise on Transifex](https://img.shields.io/badge/localise-on_transifex-green.svg)](https://app.transifex.com/veyon-solutions/veyon/)
[![license](https://img.shields.io/badge/license-GPLv2-green.svg)](LICENSE)


## Bản tùy biến cho phòng máy (fork conankiz/veyon)

Repo này là bản fork riêng của Veyon 4.11.7, tùy biến cho một phòng máy Windows (khoảng 50 máy học viên +
1 máy giáo viên). Các tính năng thêm vào đều là **plugin** chạy được trên bản cài chính thức 4.11.7, nên
không phải build lại cả Veyon.

| Tính năng | Mô tả | Ở đâu |
|---|---|---|
| Tự phát hiện máy học viên | Máy học viên tự hiện trên Veyon Master, không cần IP tĩnh hay thêm tay (hợp với DHCP). Máy giáo viên gửi broadcast UDP 11500, máy học viên trả lời, có xác thực HMAC bằng mật khẩu chung | [`plugins/networkdiscovery`](plugins/networkdiscovery/README.md) |
| Share riêng một cửa sổ | Menu nút **Demo** có thêm **Select window...**: học viên chỉ thấy vùng của cửa sổ đã chọn, và vùng này tự đi theo khi cửa sổ di chuyển hay đổi kích thước. Khi cửa sổ bị thu nhỏ, bị đóng hoặc bị cửa sổ khác đè lên, học viên thấy màn hình "The demo is paused" | [`plugins/demo`](plugins/demo) (`DemoWindowList`) |
| Share riêng một màn hình | Có sẵn trong Veyon: mũi tên ở nút Demo → chọn màn hình | — |
| Tự động cập nhật | Tác vụ hẹn giờ chạy quyền SYSTEM trên từng máy, lấy bộ cài, plugin (`*.dll`), cấu hình, khoá công khai và chính script cập nhật từ thư mục chia sẻ `\\GIAOVIEN\VeyonUpdate` | [`tools/windows`](tools/windows/HUONG-DAN.md) |
| Xả băng / đóng băng Shadow Defender | Ghi `exit` hoặc `enter` vào `ShadowDefender.txt` trong thư mục chia sẻ, cả phòng sẽ tự xả băng hoặc đóng băng. Có chống khởi động lại liên tục | [`tools/windows`](tools/windows/HUONG-DAN.md) |

### Cài đặt và cập nhật

Xem hướng dẫn chi tiết (tiếng Việt) ở [`tools/windows/HUONG-DAN.md`](tools/windows/HUONG-DAN.md). Tóm tắt:

1. Máy giáo viên: cài Veyon 4.11.7 chính thức, tạo thư mục chia sẻ `C:\VeyonUpdate`, rồi chép vào đó bộ cài,
   `networkdiscovery.dll`, `demo.dll`, `Sync-Veyon.ps1`, `veyon-config.json` và `giaovien_public_key.pem`.
2. Mỗi máy học viên (lúc đang xả băng): chạy `CaiDat-MayHocVien.bat` bằng **Run as administrator**, một lần duy nhất.
3. Những lần sau, chỉ cần chép file mới vào `C:\VeyonUpdate`. Các máy tự cập nhật lúc khởi động hoặc trong vòng 30 phút.

### Build

Workflow [`build-windows-plugin.yml`](.github/workflows/build-windows-plugin.yml) dùng MSYS2 MinGW64 để build
`networkdiscovery.dll` và `demo.dll` cho đúng bản Veyon 4.11.7 chính thức, rồi kiểm tra trên Windows: bản
chính thức nạp được plugin, các script tự cập nhật và Shadow Defender chạy đúng, danh sách cửa sổ đúng. Tải
gói `veyon-plugins-4.11.7-win64` ở trang Actions của từng lần build. Plugin chỉ chạy với đúng phiên bản Veyon
đã dùng để build: khi nâng Veyon lên bản mới phải build lại (sửa `VEYON_VERSION` trong workflow).

Các tính năng trên được làm thêm, không phải của dự án Veyon gốc. Phần bên dưới là README gốc của Veyon.


## What is Veyon?

Veyon is a free and open source software for monitoring and controlling
computers across multiple platforms. Veyon supports you in teaching in digital
learning environments, performing virtual trainings or giving remote support.

The following features are available in Veyon:

  * Overview: monitor all computers in one or multiple locations or classrooms
  * Remote access: view or control computers to watch and support users
  * Demo: broadcast the teacher's screen in realtime (fullscreen/window)
  * Screen lock: draw attention to what matters right now
  * Communication: send text messages to students
  * Start and end lessons: log in and log out users all at once
  * Screenshots: record learning progress and document infringements
  * Programs & websites: launch programs and open website URLs remotely
  * Teaching material: distribute and open documents, images and videos easily
  * Administration: power on/off and reboot computers remotely


## License

Copyright (c) 2004-2026 Tobias Junghans / Veyon Solutions.

See the file COPYING for the GNU GENERAL PUBLIC LICENSE.


## Installation and configuration

Please refer to the official Veyon Administrator Manual at https://docs.veyon.io/en/latest/admin/index.html
for information on the installation and configuration of Veyon.


## Usage

Please refer to the official Veyon User Manual at https://docs.veyon.io/en/latest/user/index.html
for information on how to use Veyon.


## Veyon on Linux

### Downloading sources

First grab the latest sources by cloning the Git repository and fetching all submodules:

	git clone --recursive https://github.com/veyon/veyon.git && cd veyon


### Installing dependencies

Requirements for Debian-based distributions:

- Build tools: g++ libc6-dev make cmake dpkg-dev
- Qt5: qtbase5-dev qtbase5-private-dev qtbase5-dev-tools qttools5-dev qttools5-dev-tools
- X11: xorg-dev libxtst-dev libfakekey-dev
- libjpeg: libjpeg-dev provided by libjpeg-turbo8-dev or libjpeg62-turbo-dev
- zlib: zlib1g-dev
- libpng: libpng-dev
- OpenSSL: libssl-dev
- PAM: libpam0g-dev
- procps: libprocps-dev
- LZO: liblzo2-dev
- QCA: libqca-qt5-2-dev
- LDAP: libldap2-dev
- SASL: libsasl2-dev

As root you can run

	apt install g++ libc6-dev make cmake qtbase5-dev qtbase5-private-dev \
	            qtbase5-dev-tools qttools5-dev qttools5-dev-tools \
	            xorg-dev libxtst-dev libfakekey-dev libjpeg-dev zlib1g-dev libpng-dev libssl-dev libpam0g-dev \
	            libprocps-dev liblzo2-dev libqca-qt5-2-dev libldap2-dev \
	            libsasl2-dev



Requirements for RedHat-based distributions:

- Build tools: gcc-c++ make cmake rpm-build
- Qt5: qt5-devel qt5-qtbase-private-devel
- X11: libXtst-devel libXrandr-devel libXinerama-devel libXcursor-devel libXrandr-devel libXdamage-devel libXcomposite-devel libXfixes-devel libfakekey-devel
- libjpeg: libjpeg-turbo-devel
- zlib: zlib-devel
- libpng: libpng-devel
- OpenSSL: openssl-devel
- PAM: pam-devel
- procps: procps-devel
- LZO: lzo-devel
- QCA: qca-devel qca-qt5-devel
- LDAP: openldap-devel
- SASL: cyrus-sasl-devel

As root you can run

	dnf install gcc-c++ make cmake rpm-build qt5-devel libXtst-devel libXrandr-devel libXinerama-devel libXcursor-devel \
             libXrandr-devel libXdamage-devel libXcomposite-devel libXfixes-devel libjpeg-turbo-devel zlib-devel libpng-devel \
             openssl-devel pam-devel procps-devel lzo-devel qca-devel qca-qt5-devel openldap-devel cyrus-sasl-devel


### Configuring and building sources

Run the following commands:

	mkdir build
	cd build
	cmake ..
	make -j4

NOTE: If you want to build a .deb or .rpm package for this software, instead of the provided cmake command, you should use:

	cmake -DCMAKE_INSTALL_PREFIX=/usr ..

to install package files in /usr instead of /usr/local.

If some requirements are not fullfilled, CMake will inform you about it and
you will have to install the missing software before continuing.

LibVNCServer and LibVNCClient are built from `3rdparty/libvncserver` with only the features Veyon
needs and linked statically by default. With `-DWITH_BUNDLED_LIBVNC=OFF` the libraries of the system
(development packages libvncserver-dev or libvncserver-devel) are used instead.

You can now generate a package (.deb or .rpm depending what system you are in).

For generating a package you can run

	fakeroot make package

Then you'll get something like veyon_x.y.z_arch.deb or veyon-x.y.z.arch.rpm

Alternatively you can install the built binaries directly (not recommended for
production systems) by running the following command as root:

	make install

### Arch linux

A PKGBUILD can be found in the [AUR](https://aur.archlinux.org/packages/veyon/).

### PPA

This PPA contains official Veyon packages for Ubuntu suitable for use both on desktop computers and ARM boards (e.g. Raspberry Pi). Even though only packages for LTS releases are available they should work for subsequent non-LTS releases as well.

	sudo add-apt-repository ppa:veyon/stable
	sudo apt-get update

## Join development

If you are interested in Veyon, its programming, artwork, testing or something like that, you're welcome to participate in the development of Veyon!

Before starting the implementation of a new feature, please always open an issue at https://github.com/veyon/veyon/issues to start a discussion about your intended implementation. There may be different ideas, improvements, hints or maybe an already ongoing work on this feature.

## Join translation team

Veyon and its documentation are translated at the Transifex platform. Please go to https://app.transifex.com/veyon-solutions/veyon and join the corresponding translation team. Please DO NOT submit pull requests for modified translation files since this would require manual Transifex synchronizations on our side.

## More information

* https://veyon.io/
* https://docs.veyon.io/
