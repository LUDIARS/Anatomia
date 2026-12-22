import { discount } from "./discount";
// @spec 会計
export function checkout(price: number) {
  const label = "会計 🧾"; // 割引を適用
  return { label, total: discount(price) };
}
