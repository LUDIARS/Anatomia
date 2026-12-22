// レジ 🛒
public class Cashier {
    public int Total(int value) { return Round(value); }
    private int Round(int n) { return n / 10 * 10; }
}
