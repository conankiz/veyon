# Plugin NetworkDiscovery: tự phát hiện máy con

Máy học viên tự hiện lên trong Veyon Master, không cần đặt IP tĩnh hay thêm máy bằng tay.
Hoạt động tốt khi mạng cấp IP bằng DHCP.

## Cách hoạt động

1. Veyon Master gửi gói UDP broadcast (mặc định cổng 11500) cứ mỗi 10 giây.
2. Veyon Server trên mỗi máy học viên trả lời trực tiếp cho Master: tên máy, IP, MAC, phòng.
3. Master thêm hoặc cập nhật máy vào danh sách. IP đổi theo DHCP thì danh sách tự cập nhật.
   Máy không trả lời quá 5 phút (chỉnh được) sẽ bị gỡ khỏi danh sách.

Gói tin được ký HMAC-SHA256 bằng **mật khẩu chung** (shared secret). Master chỉ nhận câu trả lời
cho truy vấn chính nó vừa gửi (nonce ngẫu nhiên), nên máy lạ không chèn được vào danh sách.
Việc điều khiển máy vẫn đi qua xác thực bình thường của Veyon (khoá RSA hoặc đăng nhập).

## Cấu hình (Veyon Configurator → Network discovery)

| Mục | Ý nghĩa |
|---|---|
| Answer discovery queries | Bật trên máy học viên (mặc định bật) |
| UDP port | Giống nhau trên mọi máy, mặc định 11500 |
| Shared secret | Nên đặt; giống nhau trên mọi máy |
| Location of this computer | Tên phòng. Để trống thì gom nhóm theo dải mạng, ví dụ `192.168.1.0/24` |
| Also show builtin directory | Hiện thêm phòng/máy đã khai báo thủ công (gộp phòng trùng tên) |
| Additional broadcast addresses | Địa chỉ broadcast của dải mạng khác, ví dụ `10.0.2.255` |

Trên **máy giáo viên**: vào *General → Network object directory* chọn
**"Automatic discovery"**.

Cách triển khai nhanh: cấu hình một máy, xuất file cấu hình (`veyon-cli config export`) rồi nhập
vào các máy còn lại (`veyon-cli config import`). Nếu mỗi phòng một tên, chỉnh riêng mục Location:
`veyon-cli config set NetworkDiscovery/Location "Phong 1"`.

## Lưu ý

- Broadcast không đi qua router. Nếu máy học viên ở dải mạng khác máy giáo viên, thêm địa chỉ
  broadcast của dải đó vào *Additional broadcast addresses* (router phải cho phép directed broadcast)
  hoặc dùng chung VLAN.
- Máy học viên cần cho phép UDP vào cổng 11500 cho `veyon-server` (Veyon đã tạo ngoại lệ tường lửa
  cho chương trình này khi bật tuỳ chọn firewall exception).
- Danh sách chỉ giữ trong bộ nhớ khi Master đang chạy; máy đang tắt sẽ không hiện cho tới khi bật lên.
