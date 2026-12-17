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
| Share màn hình một học viên cho cả lớp | Đã sửa lỗi của Veyon gốc: khi đang chọn máy, màn hình học viên chỉ hiện trên máy giáo viên mà không tới các máy khác. Cũng sửa lỗi bộ phát Demo cũ còn sót chặn Demo toàn màn hình | [`plugins/demo`](plugins/demo) |
| Tự động cập nhật | Tác vụ hẹn giờ chạy quyền SYSTEM trên từng máy, lấy bộ cài, plugin (`*.dll`), cấu hình, khoá công khai và chính script cập nhật từ thư mục chia sẻ `\\GIAOVIEN\VeyonUpdate` | [`tools/windows`](tools/windows/HUONG-DAN.md) |
| Chặn Internet | Nút **Internet** → **Block Internet** / **Allow Internet**. Chọn máy trước thì chỉ chặn máy đó, không chọn thì chặn cả lớp. Dùng Windows Firewall chặn mọi địa chỉ ngoài mạng nội bộ và ngoài dải mạng của chính máy (kể cả khi phòng dùng dải IP công cộng như 200.200.205.x), nên Veyon và mạng LAN vẫn chạy. Tự bật lại firewall nếu học sinh tắt. Máy đóng băng khởi động lại sẽ được Master tự chặn lại | [`plugins/internetaccess`](plugins/internetaccess) |
| Xả băng / đóng băng Shadow Defender | Ghi `exit` hoặc `enter` vào `ShadowDefender.txt` trong thư mục chia sẻ, cả phòng sẽ tự xả băng hoặc đóng băng. Có chống khởi động lại liên tục | [`tools/windows`](tools/windows/HUONG-DAN.md) |

### Triển khai mới

Hướng dẫn đầy đủ hơn ở [`tools/windows/HUONG-DAN.md`](tools/windows/HUONG-DAN.md). Ví dụ bên dưới dùng máy giáo
viên tên `GIAOVIEN` và phòng tên `Phong 1`. Nếu tên khác thì thay cho đúng.

Chuẩn bị:
- Bộ cài chính thức `veyon-4.11.7.0-win64-setup.exe` (https://github.com/veyon/veyon/releases/tag/v4.11.7)
- Gói `veyon-plugins-4.11.7-win64`, tải ở mục **Actions** của repo này (lần build mới nhất của workflow
  *Windows: NetworkDiscovery, Demo and InternetAccess plugins*). Gói gồm `networkdiscovery.dll`, `demo.dll`,
  `internetaccess.dll`, `Sync-Veyon.ps1`,
  `Install-VeyonAutoUpdate.ps1`, `CaiDat-MayHocVien.bat` và `HUONG-DAN.md`.

#### A. Máy giáo viên (làm 1 lần)

1. **Cài Veyon**: chạy bộ cài 4.11.7, cài đầy đủ (có Veyon Master).
2. **Đặt mạng là Private**: Settings → Network & Internet → chọn card mạng của phòng máy → *Private network*.
   Ở chế độ Public, tường lửa sẽ chặn Demo (cổng 11400) và việc tìm máy (UDP 11500).
3. **Tạo tài khoản đọc thư mục chia sẻ** (cần khi mạng không có domain). Mở PowerShell bằng *Run as administrator*:
   ```powershell
   net user veyonupdate MatKhauManh /add
   Set-LocalUser veyonupdate -PasswordNeverExpires $true
   ```
4. **Tạo thư mục chia sẻ** `C:\VeyonUpdate`: chuột phải → Properties → *Sharing* → *Advanced Sharing* → tick
   *Share this folder*, tên chia sẻ `VeyonUpdate` → *Permissions*: cho `veyonupdate` quyền **Read**. Ở tab
   *Security*, cũng thêm `veyonupdate` với quyền **Read**.
5. **Chép vào `C:\VeyonUpdate`**: bộ cài `veyon-4.11.7.0-win64-setup.exe`, `networkdiscovery.dll`, `demo.dll`, `internetaccess.dll`
   và `Sync-Veyon.ps1`.
6. **Cài tự cập nhật cho máy giáo viên**. Bước này đồng thời cài plugin vào Veyon. Trong PowerShell admin, tại
   thư mục đã giải nén gói:
   ```powershell
   .\Install-VeyonAutoUpdate.ps1 -Source C:\VeyonUpdate -Role Teacher -Location "Phong 1"
   ```
7. **Cấu hình trong Veyon Configurator**:
   - *General → Network object directory*: chọn **Automatic discovery**.
   - Tab *Network discovery*: đặt **Shared secret** (một mật khẩu bất kỳ, sẽ giống nhau trên mọi máy) và
     *Location of this computer* = `Phong 1`.
   - *Authentication*: chọn **Key file authentication**. Ở trang *Authentication keys*, tạo cặp khoá tên `giaovien`.
   - *File transfer* (gửi và thu bài):
     - *Source directory (remote)*: `%DOCUMENTS%\BaiLam`, thư mục học viên làm bài.
     - *Destination directory (remote)*: `%DOCUMENTS%\BaiLam`, nơi chép đề.
     - *Store collected files in*: ví dụ `E:\BaiThu`.
     - *Group collected files*: **Store files in subdirectories**, *Grouping attribute 1* = **Device name**. Phải chọn
       tên máy, vì nếu mọi máy cùng đăng nhập `admin` thì tách theo tên đăng nhập sẽ dồn bài vào một thư mục.
   - Bấm **Apply** để lưu.
8. **Xuất cấu hình và khoá công khai** vào thư mục chia sẻ:
   ```powershell
   & "C:\Program Files\Veyon\veyon-cli.exe" config export C:\VeyonUpdate\veyon-config.json
   & "C:\Program Files\Veyon\veyon-cli.exe" authkeys export giaovien/public C:\VeyonUpdate\giaovien_public_key.pem
   ```
9. **Kiểm tra**: `Get-Service VeyonService` phải báo *Running*. Mở Veyon Master: ở nút Demo có mũi tên chọn
   màn hình hoặc **Select window...**.

Lưu ý: khi Demo, hãy dùng trực tiếp máy giáo viên. Nếu điều khiển máy giáo viên qua Remote Desktop, học viên chỉ
thấy màn hình khoá.

#### B. Máy học viên (làm 1 lần mỗi máy)

1. **Xả băng Shadow Defender bằng tay** (nếu có). Mọi thứ cài trong lúc đóng băng sẽ mất sau khi khởi động lại.
2. **Đặt mạng là Private**, như bước A.2.
3. Chép 3 file `CaiDat-MayHocVien.bat`, `Install-VeyonAutoUpdate.ps1` và `Sync-Veyon.ps1` vào USB, cùng một thư mục.
   Mở `CaiDat-MayHocVien.bat` bằng Notepad, sửa một lần cho cả phòng:
   ```bat
   set SOURCE=\\GIAOVIEN\VeyonUpdate
   set SHAREUSER=GIAOVIEN\veyonupdate
   set LOCATION=Phong 1
   set SHADOWDEFENDER=ask
   ```
   Nếu máy không có Shadow Defender thì để trống `SHADOWDEFENDER=`.
4. Trên máy học viên: chuột phải `CaiDat-MayHocVien.bat` → **Run as administrator**. Nhập mật khẩu của
   `veyonupdate`, sau đó nhập mật khẩu Shadow Defender. Script sẽ tự cài Veyon (không có Master), plugin, cấu hình
   và khoá của máy giáo viên. Mật khẩu được mã hoá lưu trên máy, chỉ tài khoản SYSTEM đọc được.
5. **Kiểm tra**: máy hiện lên trong Veyon Master trên máy giáo viên sau khoảng 10 giây. Nếu không thấy, xem
   `C:\ProgramData\VeyonUpdate\sync.log`.
6. **Đóng băng lại**: bằng tay, hoặc ghi `enter` vào `C:\VeyonUpdate\ShadowDefender.txt` trên máy giáo viên.

#### C. Dùng hằng ngày (chỉ thao tác trên máy giáo viên)

| Muốn | Làm |
|---|---|
| Cập nhật Veyon, plugin, cấu hình, script | Chép file mới đè vào `C:\VeyonUpdate`. Các máy tự cập nhật lúc khởi động hoặc trong vòng 30 phút. Máy giáo viên thì mở lại Veyon Master sau khi cập nhật |
| Cập nhật ngay trên máy giáo viên | `Start-ScheduledTask "Veyon Auto Update"` (PowerShell admin) |
| Cập nhật ngay các máy học viên | Trong Veyon Master, chọn máy → **Reboot**. Máy cập nhật khoảng 1 phút sau khi khởi động |
| Xả băng cả phòng (để cài phần mềm) | Ghi `exit` vào `C:\VeyonUpdate\ShadowDefender.txt`, rồi Reboot các máy hoặc chờ tối đa 30 phút |
| Đóng băng lại | Ghi `enter` vào file đó. Máy đóng băng ngay, không cần khởi động lại |
| Share một cửa sổ | Mũi tên ở nút Demo → **Select window...** → chọn cửa sổ → bấm Demo → bấm vào cửa sổ đó để đưa nó lên trước |
| Share màn hình một học viên cho cả lớp | Bấm chọn **đúng 1 máy** → mũi tên ở nút Demo → **Share selected user's screen in fullscreen mode** (hoặc *in a window*). Bấm Demo lần nữa để dừng |
| Phát đề | Nút **Distribute** → thêm file → chọn **Transfer and open file(s) with associated program** → thư mục đích `Documents/BaiLam/` (hoặc để trống) → **Start** |
| Thu bài | Nút **Collect** → kiểm tra thư mục và loại file (ví dụ `*.docx;*.pdf`) → **Start**. Bài nằm ở `E:\BaiThu\<ngày giờ>\<tên máy>\` |
| Theo dõi kỹ vài máy | Nút **Spotlight** → chọn máy → **Add selected computers** (hoặc bấm chuột giữa vào ô máy). Chỉ giáo viên thấy |
| Chặn Internet (lướt web, xem video) | Chọn vài máy (hoặc không chọn máy nào = cả lớp) → nút **Internet** → **Block Internet**. Ô máy bị chặn có biểu tượng quả địa cầu đỏ. Mở lại: **Internet** → **Allow Internet** |
| Đổi tên phòng của một máy | Trên máy đó (đang xả băng), PowerShell admin: xem mục *Đổi tên phòng* bên dưới |

Khi đang đóng băng, các cập nhật sẽ mất sau mỗi lần khởi động lại, nhưng máy sẽ tự chép lại. Muốn giữ hẳn thì xả
băng, cho máy cập nhật xong rồi đóng băng lại.

#### D. Giải thích các chức năng hay dùng

**Gửi đề (Distribute)**
- *Overwrite existing files*: ghi đè nếu máy học viên đã có file trùng tên. Nếu không tick, máy đó báo lỗi và không
  nhận file. Cẩn thận khi gửi file trùng tên với bài học viên đang làm.
- *Transfer only* / *Transfer and open file(s) with associated program* / *Transfer and open destination folder*: chỉ
  chép; chép rồi mở file bằng chương trình mặc định; hoặc chép rồi mở thư mục chứa file.
- *Destination directory on remote computers*: để trống thì dùng thư mục đã cấu hình; đường dẫn tương đối
  (`Desktop/`, `Documents/BaiLam/`) tính từ `C:\Users\<học viên>`; đường dẫn tuyệt đối (`D:\BaiLam`) dùng nguyên.
  Thư mục chưa có thì tự tạo.

**Thu bài (Collect)**
- *Source directory on remote computers*: thư mục lấy bài, cách ghi giống như trên. Để trống thì dùng cấu hình
  (mặc định là Documents).
- *File pattern*: loại file cần thu, ví dụ `*.docx;*.pdf`. Để trống thì thu tất cả (trừ `*.lnk`).
- *Subfolder handling*: chỉ lấy file ở thư mục gốc, hoặc lấy cả thư mục con.
- *Local destination directory*: nơi lưu trên máy giáo viên. Mỗi lần thu là một thư mục con theo ngày giờ.
- Nếu học viên còn mở file, máy học viên sẽ nhắc lưu và đóng file trước khi thu.

**Spotlight, Screenshots, Slideshow**: phóng to màn hình vài máy để giáo viên theo dõi kỹ (chỉ giáo viên thấy);
xem lại ảnh chụp màn hình; tự động chuyển lần lượt qua từng máy. Trong Spotlight, nút *Update computers in realtime*
cho hình cập nhật liên tục.

**Đổi tên phòng** của một máy (tên phòng lưu riêng trên từng máy). Xả băng máy đó, rồi chạy trong PowerShell admin:
```powershell
& "C:\Program Files\Veyon\veyon-wcli.exe" config set NetworkDiscovery/Location "PM05"
$f = "C:\ProgramData\VeyonUpdate\settings.json"
$s = Get-Content $f -Raw | ConvertFrom-Json; $s.Location = "PM05"; $s | ConvertTo-Json | Set-Content $f
Restart-Service VeyonService
```
Tên phải gõ giống hệt tên phòng của các máy khác. Mục phòng cũ trên Veyon Master sẽ tự biến mất sau khoảng 5 phút.

**Khi gặp sự cố**
- Demo chỉ xoay vòng: kiểm tra `Get-Service VeyonService` trên máy giáo viên phải là *Running*, và mạng phải là *Private*.
- Máy không hiện trên Master: xem `C:\ProgramData\VeyonUpdate\sync.log` trên máy đó.
- Cần log chi tiết: `veyon-wcli config set Logging/LogLevel 5`, khởi động lại dịch vụ, rồi xem
  `C:\Windows\Temp\Veyon*.log` (log của máy học viên) hoặc `%TEMP%\VeyonMaster.log` (log của Master). Xong thì
  đặt lại `Logging/LogLevel 3`.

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
