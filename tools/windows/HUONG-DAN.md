# Cài đặt và tự động cập nhật Veyon cho phòng máy Windows

Mục tiêu: chỉ phải đụng vào từng máy **một lần**. Từ lần sau, muốn cập nhật thì chép file mới vào một
thư mục chia sẻ, mọi máy sẽ tự cập nhật khi khởi động hoặc trong vòng 30 phút.

## Cách hoạt động

- Trên máy giáo viên (hoặc một máy chủ), tạo thư mục chia sẻ `VeyonUpdate`.
- Mỗi máy có một tác vụ hẹn giờ "Veyon Auto Update" (chạy dưới quyền SYSTEM, lúc khởi động và mỗi 30 phút)
  chạy `Sync-Veyon.ps1`. Script này so sánh với thư mục chia sẻ và chỉ làm những việc cần:
  - Có `veyon-X.Y.Z.0-win64-setup.exe` mới hơn bản đang cài, thì cài im lặng (máy học viên không cài Veyon Master).
  - `networkdiscovery.dll` khác bản đang có, thì chép vào thư mục `plugins`.
  - `veyon-config.json` thay đổi, thì nhập cấu hình (giữ nguyên tên phòng riêng của từng máy).
  - Sau đó khởi động lại dịch vụ Veyon nếu cần.
- Nhật ký: `C:\ProgramData\VeyonUpdate\sync.log` trên từng máy.

## Bước 1: chuẩn bị thư mục chia sẻ (làm 1 lần)

1. Trên máy giáo viên, tạo thư mục, ví dụ `C:\VeyonUpdate`, rồi chia sẻ với tên `VeyonUpdate`, quyền **Read**.
2. Chép vào đó:
   - `veyon-4.11.7.0-win64-setup.exe` (bộ cài chính thức, tải từ https://github.com/veyon/veyon/releases)
   - `networkdiscovery.dll`, `demo.dll` và `exammode.dll` (tải gói `veyon-plugins-4.11.7-win64` ở mục Actions của repo này)
   - `Sync-Veyon.ps1`: để các máy tự lấy bản script mới
   - `veyon-config.json`: cấu hình xong trên máy giáo viên trong Veyon Configurator rồi xuất ra
     (`veyon-cli config export C:\VeyonUpdate\veyon-config.json`). Trong cấu hình nên đặt:
     - *General → Network object directory*: **Automatic discovery**
     - *Network discovery → Shared secret*: một mật khẩu bất kỳ, giống nhau trên mọi máy
     - *Authentication*: chọn *Key file authentication*, tạo cặp khoá tên `giaovien`
   - `giaovien_public_key.pem`: khoá công khai của máy giáo viên, để máy học viên cho phép máy giáo viên điều khiển
     (`veyon-cli authkeys export giaovien/public C:\VeyonUpdate\giaovien_public_key.pem`).
     Script tự nhập khoá này trên máy học viên.

**Mạng không có domain (workgroup):** tạo một tài khoản Windows thường trên máy giáo viên, ví dụ
`veyonupdate`, cho tài khoản này quyền đọc thư mục chia sẻ. Lúc cài ở bước 2 thì truyền thêm
`-ShareUser GIAOVIEN\veyonupdate` (đã có sẵn trong file .bat). Mật khẩu được mã hoá lưu trên từng máy, chỉ tài khoản SYSTEM đọc được.

## Bước 2: cài trên từng máy học viên (làm 1 lần mỗi máy)

1. Chép cả thư mục script (`Install-VeyonAutoUpdate.ps1`, `Sync-Veyon.ps1`, `CaiDat-MayHocVien.bat`) vào USB.
2. Mở `CaiDat-MayHocVien.bat` bằng Notepad, sửa `SOURCE` (đường dẫn chia sẻ), `SHAREUSER` (tài khoản đọc thư mục) và `LOCATION` (tên phòng). Script sẽ hỏi mật khẩu của tài khoản đó.
3. Trên mỗi máy: bấm chuột phải vào `CaiDat-MayHocVien.bat` rồi chọn **Run as administrator**.
   Script sẽ cài Veyon, plugin và cấu hình ngay, đồng thời đăng ký tác vụ tự cập nhật.

Máy giáo viên làm tương tự nhưng thêm `-Role Teacher` để cài cả Veyon Master.

Nếu máy đã có quyền quản trị từ xa (domain, PowerShell Remoting), có thể chạy lệnh cài từ xa thay vì dùng USB:

```powershell
$pcs = 1..50 | ForEach-Object { "PC{0:D2}" -f $_ }
Invoke-Command -ComputerName $pcs -FilePath .\Install-VeyonAutoUpdate.ps1 -ArgumentList "\\GV-PC\VeyonUpdate"
```

Với domain, cũng có thể đặt `CaiDat-MayHocVien.bat` làm Startup Script trong Group Policy.

## Bước 3: những lần cập nhật sau

| Muốn cập nhật | Làm gì |
|---|---|
| Plugin (tính năng mới) | Chép `networkdiscovery.dll` / `demo.dll` / `exammode.dll` mới đè vào thư mục chia sẻ |
| Cấu hình | Xuất lại `veyon-config.json` vào thư mục chia sẻ |
| Script tự cập nhật | Chép `Sync-Veyon.ps1` mới vào thư mục chia sẻ: các máy tự thay và chạy bản mới |
| Phiên bản Veyon | Chép bộ cài mới vào, **kèm** `networkdiscovery.dll` build cho đúng phiên bản đó |

Các máy tự cập nhật khi khởi động lại hoặc trong vòng 30 phút. Không cần đụng vào từng máy nữa.

**Lưu ý:** plugin chỉ chạy với đúng phiên bản Veyon nó được build. Khi nâng Veyon lên phiên bản mới,
phải build lại plugin (sửa `VEYON_VERSION` trong `.github/workflows/build-windows-plugin.yml` và
cập nhật code lên phiên bản tương ứng).

## Share riêng một cửa sổ (Demo)

Bản `demo.dll` trong gói này thêm vào menu của nút **Demo** (mũi tên nhỏ cạnh nút) mục **Select window...**:

1. Chép `demo.dll` vào thư mục chia sẻ `C:\VeyonUpdate` (cùng chỗ với `networkdiscovery.dll`). Các máy tự cập nhật
   như plugin khác. Trên máy giáo viên, **tắt và mở lại Veyon Master** sau khi cập nhật để nạp bản mới.
2. Trong Veyon Master: mũi tên ở nút Demo → **Select window...** → chọn cửa sổ (ví dụ PowerPoint, trình duyệt).
   Menu sẽ hiện "Window: <tên cửa sổ>".
3. Bấm Demo như bình thường. Học viên chỉ thấy vùng của cửa sổ đó; di chuyển hay đổi kích thước cửa sổ thì
   màn hình học viên tự đi theo.
4. Muốn share lại cả màn hình: chọn **All screens** (hoặc một màn hình) trong cùng menu.

Khi cửa sổ đang share bị thu nhỏ, bị đóng hoặc bị cửa sổ của ứng dụng khác đè lên (kể cả Veyon Master),
màn hình học viên chuyển sang màu đen với dòng "The demo is paused", để học viên không thấy nội dung khác.
Đưa cửa sổ lên trên cùng lại là học viên thấy tiếp. Vì vậy sau khi bấm Demo, hãy bấm vào cửa sổ cần share để
đưa nó lên trước Veyon Master. Menu, hộp thoại của chính ứng dụng đang share thì không làm tạm dừng.
Cả máy giáo viên và máy học viên đều phải có `demo.dll` mới.

## Chế độ thi

Học viên chỉ dùng được trang làm bài trong Microsoft Edge hoặc Google Chrome toàn màn hình. Máy giáo viên và máy học viên đều cần
`exammode.dll`: chép vào thư mục chia sẻ `C:\VeyonUpdate`, các máy tự cập nhật khi khởi động hoặc trong vòng 30 phút.
Mở lại Veyon Master để thấy hai nút **Start exam** và **End exam**.

1. Chọn các máy sẽ thi (không chọn máy nào là cả phòng), bấm **Start exam**.
2. *Exam page*: dán địa chỉ trang làm bài. Các trang đã dùng được lưu lại trong danh sách.
3. *Other allowed websites*: những trang khác được phép mở, mỗi dòng một trang. Trang làm bài đã tự được phép.
   Nếu trong bài có phần hiện "bị chặn" (video, hình nhúng từ trang khác) thì thêm trang đó vào đây.
4. Đánh dấu *Allow signing in with Google or Microsoft* nếu phải đăng nhập bằng tài khoản Google hoặc Microsoft.
5. *Browser*: chọn Edge hoặc Chrome. Chrome phủ kín màn hình và không có nút X. Máy không có Chrome (hoặc Chrome chỉ
   cài riêng cho một tài khoản Windows) thì dùng Edge. Trong Chrome không thấy thanh tab: trang nào mở thêm tab thì
   chuyển qua lại bằng Ctrl+Tab.
6. Đặt thời gian (*Duration*) rồi bấm **Start exam**.

**Kết thúc**
- **End exam**: chọn đóng ngay hoặc sau 1, 2, 5 phút để học viên kịp nộp. Đến lúc đó trang làm bài bị đóng và máy mở khoá,
  phần chưa nộp sẽ mất. Máy học viên còn `exammode.dll` cũ thì luôn đóng ngay.
- Hết giờ: máy tự mở khoá nhưng trang làm bài vẫn mở để học viên kịp nộp. Đóng trang bằng Alt+F4.
- Mất mạng, tắt máy giáo viên hoặc khởi động lại máy học viên: máy vẫn khoá đến khi hết giờ.
  Riêng máy đang đóng băng Shadow Defender thì khởi động lại sẽ mất trạng thái thi và máy hết khoá: bấm lại
  **Start exam** cho máy đó.
- Thêm giờ: bấm **Start exam** với cùng trang và số phút mới (tính từ lúc bấm). Bài đang làm không bị tải lại.

**Đồng hồ đếm ngược**: hiện ở góc trên màn hình học viên trong suốt giờ thi, màu cam khi còn 5 phút, màu đỏ ở phút cuối.
Đồng hồ tính theo *Duration* đã đặt, không lấy từ trang làm bài, nên đặt hai bên khớp nhau.

**Dặn học viên không bấm nút X của Edge**: trang tự mở lại nhưng phần chưa nộp có thể mất và phải đăng nhập lại.

**Tự chụp màn hình**: học viên mở được ứng dụng khác trong giờ thi thì Veyon Master chụp màn hình máy đó, rồi ứng dụng
bị thu nhỏ sau khoảng 3 giây. Xem ảnh ở mục *Screenshots* (cạnh dưới cửa sổ Veyon Master). Veyon Master phải đang mở và
đang hiện máy đó. Bấm phím bị chặn hoặc mở trang bị chặn thì không chụp. Mỗi máy tối đa 1 ảnh mỗi 5 giây.

**Không chặn được**: Ctrl+Alt+Del (nhưng ứng dụng mở từ đó sẽ bị thu nhỏ), điện thoại, và tìm kiếm hoặc AI nằm
trong chính trang được phép. Vì vậy đừng thêm `google.com` hay `bing.com` vào danh sách.

Các ứng dụng khác chỉ bị thu nhỏ, không bị đóng, nên bài đang mở trong Word không mất. Nên thử trên 1 máy với đúng
trang làm bài trước khi dùng cho cả phòng.

## Xả băng / đóng băng Shadow Defender cho cả phòng

Không cần bấm vào biểu tượng Shadow Defender trên từng máy. Tác vụ tự cập nhật (chạy quyền SYSTEM, nên không
bị bảng UAC chặn) đọc file `ShadowDefender.txt` trong thư mục chia sẻ:

| Nội dung `ShadowDefender.txt` | Kết quả trên máy học viên |
|---|---|
| `exit` | Xả băng ổ C: máy đang đóng băng sẽ tự khởi động lại và vào lại ở chế độ thường |
| `enter` | Đóng băng ổ C ngay, không cần khởi động lại |
| `exit C D` / `enter C D` | Như trên, cho nhiều ổ |
| (không có file, hoặc file trống) | Không làm gì |

Mỗi máy kiểm tra trạng thái hiện tại (`CmdTool /list`) trước, nên chỉ làm khi cần: máy đã xả băng thì không
khởi động lại nữa, máy đã đóng băng thì không đóng băng lại. Để không bao giờ bị khởi động lại liên tục, mỗi
lần sửa file thì máy chỉ thử xả băng tối đa 2 lần; nếu vẫn không được, máy ghi lỗi vào `sync.log` và thôi.

Quy trình cài phần mềm cho cả phòng:

1. Trên máy giáo viên, mở `C:\VeyonUpdate\ShadowDefender.txt` bằng Notepad, ghi `exit`, lưu lại.
2. Trong vòng 30 phút, các máy đang mở sẽ tự khởi động lại và xả băng. Muốn nhanh hơn thì trong Veyon Master
   chọn cả phòng rồi bấm **Reboot**: các máy sẽ xả băng khoảng 1 phút sau khi khởi động.
3. Cài phần mềm.
4. Sửa file thành `enter`, lưu lại. Các máy tự đóng băng trong vòng 30 phút, hoặc ngay khi khởi động lại.

**Cài đặt (1 lần mỗi máy):** mật khẩu Shadow Defender được hỏi khi chạy `CaiDat-MayHocVien.bat`
(dòng `set SHADOWDEFENDER=ask`), rồi mã hoá lưu trên máy, chỉ tài khoản SYSTEM đọc được. Không ghi mật khẩu
vào thư mục chia sẻ. Máy đã cài trước đây thì **xả băng bằng tay một lần**, chạy lại `CaiDat-MayHocVien.bat`
mới, rồi đóng băng lại. Nếu chạy khi đang đóng băng thì cài đặt sẽ mất sau khi khởi động lại.

## Gỡ tự động cập nhật

```powershell
Unregister-ScheduledTask -TaskName "Veyon Auto Update" -Confirm:$false
Remove-Item -Recurse C:\ProgramData\VeyonUpdate
```
