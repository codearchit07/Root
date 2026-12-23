// DemoIndexer.gs — exercises the operator[] / operator[]= indexer-
// overload language feature directly (see lang/List.gs and
// lang/Dictionary.gs for real-world uses). Lets a class support
// obj[key] = value / value = obj[key] syntax, same as built-in arrays,
// with any key type (not just int) and user-defined get/set logic.
import System;

class Grid {
    private int[] cells;
    private int Width;

    public Grid(int w, int h) {
        this.Width = w;
        this.cells = new int[w * h];
    }

    public fn operator[](int flatIndex) -> int {
        return this.cells[flatIndex];
    }
    public fn operator[]=(int flatIndex, int value) {
        this.cells[flatIndex] = value;
    }

    public fn At(int x, int y) -> int {
        return this[y * this.Width + x];
    }
    public fn SetAt(int x, int y, int value) {
        this[y * this.Width + x] = value;
    }
}

public class DemoIndexer {
    public static fn Main(String[] args) -> int {
        Grid g = new Grid(4, 4);
        g.SetAt(1, 1, 42);
        g.SetAt(2, 2, 99);
        print("g.at(1,1) = " + g.At(1, 1));
        print("g.at(2,2) = " + g.At(2, 2));
        print("g[5] (flat index) = " + g[5]);
        g[5] = 7;
        print("g[5] after direct set = " + g[5]);
        return 0;
    }
}
