#include "../src/usb_pd.h"
#include <assert.h>
#include <stdio.h>

static void check(unsigned board, unsigned mv, unsigned pdo, unsigned rdo, unsigned expected)
{
    unsigned actual;
    const unsigned bq[] = {100, 150, 500, 900, 1200, 1500, 2000, 3000};
    unsigned code = SwBatCurrentCode(board, mv, pdo, rdo, &actual);
    assert(actual == expected);
    if (actual == 0)
        assert(code == 0x80);
    else
        assert(code < 8 && bq[code] == actual);
}
int main(void)
{
    check(SwBatLite, 5000, 3000, 3000, 2000);
    check(SwBatLite, 9000, 3000, 3000, 1500);
    check(SwBatLite, 12000, 3000, 3000, 1200);
    check(SwBatLite, 15000, 2600, 2000, 900);
    check(SwBatLite, 9000, 3000, 1500, 900);
    check(SwBatLite, 5000, 3000, 400, 0);
    check(SwBatLite, 9000, 3000, 0, 500);
    check(SwBatLite, 5000, 600, 0, 100);
    check(SwBatLite, 5000, 400, 0, 0);
    check(SwBatErista, 9000, 3000, 0, 2000);
    check(SwBatErista, 15000, 1000, 0, 900);
    for (unsigned board=SwBatIowa;board<=SwBatAula;++board) {
        check(board,5000,3000,3000,2000);
        check(board,9000,3000,3000,2000);
        check(board,12000,3000,3000,1500);
        check(board,15000,2600,2000,1200);
        check(board,9000,3000,1500,900);
        check(board,5000,3000,400,0);
        check(board,9000,3000,0,500);
        check(board,20000,3000,3000,500);
    }
    assert(SwBatBoardMatches(SwBatErista,0x2111,0xfc));
    assert(SwBatBoardMatches(SwBatLite,0x2121,0x200f8));
    assert(!SwBatBoardMatches(SwBatErista,0x2120,4));
    assert(!SwBatBoardMatches(SwBatLite,0x2120,0x20100));
    assert(SwBatBoardMatches(SwBatIowa,0x2121,0x104f8));
    assert(SwBatBoardMatches(SwBatAula,0x2120,0x40000));
    assert(!SwBatBoardMatches(SwBatIowa,0x2120,0x20000));
    assert(!SwBatBoardMatches(SwBatAula,0x2110,0x40000));
    assert(!SwBatBoardMatches(SwBatAula,0x2120,0x40004));
    assert(!SwBatBoardMatches(SwBatLite,0x2120,0x40000));
    puts("PD contract, distinct Vali/Iowa/Aula limits, board identity and legacy current bins passed");
}
