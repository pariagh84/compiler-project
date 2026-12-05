# جدول نمادها و حل نام در فاز دوم

این بخش جدول نمادها، حوزه‌های واژگانی، اتصال شناسه‌ها و تحلیل محافظه‌کارانهٔ مقداردهی را روی AST موجود انجام می‌دهد. بررسی نوع، JSON، Completion، Hover و اتصال معنایی به CLI در این بخش پیاده‌سازی نشده‌اند.

## معماری و عمر داده‌ها

`semantics::Resolver` یک نتیجهٔ مستقل برای یک AST می‌سازد. گذر اول اعلان‌های سراسری را جمع می‌کند؛ گذر دوم initializerها و بدنه‌ها را تحلیل می‌کند. هیچ تغییری در AST انجام نمی‌شود. ارتباط‌ها در جدول‌های جانبی نگهداری می‌شوند.

`SymbolId` و `ScopeId` اندیس پایدار در نتیجهٔ تحلیل هستند. نمادها و حوزه‌ها در `deque` قرار دارند و افزودن عضو، آدرس اعضای قبلی را عوض نمی‌کند. شناسه‌ها میان دو نسخهٔ متفاوت فایل شناسهٔ دائمی نیستند. برای تحلیل دوباره یک Resolver جدید بسازید.

نتیجه مالک نمادها، حوزه‌ها، ارجاع‌ها و پیام‌هاست؛ اشاره‌گرهای `Node*` و `TypeRef::syntax` قرض‌گرفته‌شده‌اند. AST باید تا پایان استفاده از نتیجه زنده و بدون تغییر ساختاری بماند. RangeProvider فقط هنگام ساخت نتیجه خوانده می‌شود؛ دادهٔ بازه‌ها باید در طول ساخت معتبر باشد. APIهای خواندن نتیجه، داده‌ها را تغییر نمی‌دهند.

## قرارداد حوزه و اعلان

- حوزهٔ صفر سراسری است. پارامترها و بلوک اصلی تابع یک حوزه دارند. بنابراین `f: function void(x: integer) = { x: integer; }` اعلان تکراری است. هر بلوک داخلی حوزهٔ فرزند می‌سازد.
- جست‌وجو از داخلی‌ترین حوزه به بیرون است. نماد محلی قبل از انتهای نام اعلانش قابل مشاهده نیست؛ اگر هنوز به اعلان داخلی نرسیده باشیم، نام بیرونی قابل انتخاب است.
- نام متغیر در initializer خودش قابل مشاهده است؛ `x: integer = x;` به خود x وصل می‌شود و برای متغیر محلیِ مقداردهی‌نشده هشدار دارد.
- جمع‌آوری اولیهٔ globals باعث دسترسی به اعلان‌های آینده نمی‌شود. سیاست این نسخه، اعلان پیش از استفاده است؛ تابع از داخل بدنهٔ خودش قابل فراخوانی است، اما برای فراخوانی تابعی که پایین‌تر تعریف می‌شود، پروتوتایپ قبلی لازم است.
- صورت فاز دوم تأکید می‌کند ارجاع پیشرو نباید صرفاً به‌دلیل جمع‌آوری نام‌ها مجاز شود، ولی تمام جزئیات ترتیب اعلان را به‌تنهایی تعیین نمی‌کند. قرارداد بالا تفسیر محدودِ سازگار با حوزه‌های Cمانند است؛ اگر قرارداد کلاس متفاوت باشد، نقطهٔ تغییر `lookup` و فیلتر `visibleSymbols` است.
- پروتوتایپ و تعریف یک تابع در یک حوزه به یک نماد وصل می‌شوند. تمام اعلان‌ها و امضاهای نحوی آن‌ها نگهداری می‌شوند. تعریف دوم با بدنه خطاست. پروتوتایپ‌های تکرارشده برای بررسی سازگاری به Type Checker تحویل داده می‌شوند؛ پذیرش موقت آن‌ها تأیید سازگاری نوع نیست.
- پارامترهای پروتوتایپ حوزهٔ جدا دارند و بیرون از header قابل مشاهده نیستند. Parser فعلی پروتوتایپ محلی را هم می‌پذیرد؛ در این نسخه آن اعلان یک binding محلی است. یکسان‌سازی هویت خارجی آن با تابع سراسری انجام نمی‌شود؛ دامنهٔ پشتیبانی اجباری، پروتوتایپ‌های سراسری است.
- نام‌های همسان در حوزه‌های متفاوت هویت مستقل دارند؛ نام یکسان در همان حوزه، به‌جز حالت تابع بالا، خطاست.

## خواندن، نوشتن و جریان مقداردهی

هر Reference دارای `Read`، `Write` یا `ReadWrite` است. `x = 1` مرجع نوشتن ثبت می‌کند و `is_used` را فعال نمی‌کند. در انتساب، RHS پیش از LHS بررسی می‌شود؛ `x = x + 1` خواندن x را قبل از مقداردهی می‌بیند. `x++` خواندن و نوشتن دارد و مقدار نامشخص قبلی را به مقداردهی معتبر تبدیل نمی‌کند. خواندن اندیس آرایه جدا از نوشتن عنصر ثبت می‌شود.

وضعیت تحلیل در `Flow::initialized` نگهداری می‌شود، نه در `Symbol::is_initialized`:

- پارامترها در ورود به تابع مقدار دارند.
- متغیر محلی scalar بدون initializer در مجموعه نیست.
- انتساب با RHS حل‌نشده، متغیر را مقداردهی‌شده نمی‌کند. نوع‌درستی RHS هنوز مسئول Type Checker است.
- در if/else اشتراک مجموعه‌های مسیرهای ادامه‌پذیر گرفته می‌شود. بدون else، مسیر اجرا نشدن then هم در نظر گرفته می‌شود.
- مسیر دارای return وارد اشتراک مسیرهای ادامه‌پذیر نمی‌شود. خواندن‌های بعد از return هنوز برای اتصال نحوی و ارجاع‌ها ثبت می‌شوند، ولی هشدار مقداردهی برای مسیر غیرقابل‌دسترسی تولید نمی‌شود.
- initializer و اولین condition حلقه حتماً تحلیل می‌شوند. اثر بدنه و update برای بعد از حلقه قطعی محسوب نمی‌شود؛ حتی حلقهٔ ظاهراً بی‌نهایت بهینه‌سازی نمی‌شود.
- سمت راست `&&` و `||` ممکن است اجرا نشود؛ اثر مقداردهی آن با حالت اجرا نشدن ادغام می‌شود.
- تحلیل ثابت شرط‌ها، fixed point حلقه، aliasها و اثر بین‌تابعی فراخوانی‌ها انجام نمی‌شود. عبارت هشدار «ممکن است پیش از انتساب خوانده شود» است، نه ادعای وقوع قطعی در اجرا.
- مقداردهی پیش‌فرض آرایه‌ها صفر در نظر گرفته می‌شود. وضعیت جداگانهٔ هر عنصر دنبال نمی‌شود و نوشتن یک عنصر تمام آرایه را مقداردهی‌شده نمی‌کند.
- برای scalarهای سراسری بدون initializer، مقداردهی پیش‌فرض در آغاز برنامه فرض شده است. صورت فاز دوم این جزئیات را صریح تعیین نمی‌کند؛ این یک فرض ثبت‌شده است، نه نتیجهٔ تحلیل بین‌تابعی. بررسی ثابت‌بودن initializer سراسری، اندازهٔ آرایه و اعتبار lvalue به Type Checker تعلق دارد.

`is_initialized` خلاصهٔ وضعیت شناخته‌شده در خروج تحلیل‌شدهٔ حوزه است (برای globals مقدار پیش‌فرض و برای پارامترها مقدار ورودی). این فیلد پاسخ وضعیت یک متغیر در مکان‌نمای دلخواه نیست. `is_used` یعنی دست‌کم یک ارجاع خواندن در AST باقی‌مانده دیده شده است؛ تحلیل dead-code انجام نمی‌شود. پیام Unused تنها برای متغیرها، پس از تحلیل صادر می‌شود؛ نه برای تابع و پارامتر.

## API و اتصال به سایر بخش‌ها

| API یا فیلد | کاربرد |
|---|---|
| `symbolFor(node)` | نماد اعلان یا شناسهٔ حل‌شده؛ برای نام حل‌نشده nullptr |
| `scopeFor(node)` | حوزهٔ مرتبط با گرهٔ پیمایش‌شده؛ در نبود اطلاعات nullopt |
| `scopeAt(location)` | داخلی‌ترین حوزه در بازهٔ منبع |
| `visibleSymbols(location)` | نمادهای قابل مشاهده در موقعیت، مرتب بر اساس نام |
| `visibleSymbols(scopeId, location)` | همان جست‌وجو با حوزهٔ معلوم توسط فراخواننده |
| `symbol(id).definition_loc` | محل نخستین اعلان |
| `symbol(id).declarations` | همهٔ اعلان‌ها؛ از جمله پروتوتایپ و تعریف |
| `symbol(id).references` | محل، طول، گره و نوع دسترسی هر استفاده |
| `symbol(id).signatures` | امضای هر اعلان تابع و وضعیت داشتن بدنه |
| `diagnostics()` | پیام‌های semantic با Severity و طول ناحیه |
| `positionQueriesAvailable()` | آیا تمام حوزه‌های ساخته‌شده بازهٔ معتبر دارند؟ |
| `hasIncompleteScopes()` | آیا Error در AST باقی‌مانده مشاهده شده است؟ |
| `positionInSource(text, file, line, column)` | تبدیل مختصات یک‌مبنایی به offset واقعی؛ رد مختصات نامعتبر |

ستایش و مصرف‌کنندهٔ Completion باید از هویت نمادها و خروجی `visibleSymbols` استفاده کنند؛ فیلتر پیشوند، رتبه‌بندی و تشخیص نوع آرگومان در این ماژول وجود ندارد. overload دارای ScopeId مسئولیت صحت حوزهٔ ورودی را به فراخواننده می‌دهد؛ برای مکان‌نمای معمول از overload موقعیتی استفاده کنید.

### اتصال Type

مدل Type مشترک در شاخهٔ مبنا وجود ندارد. `TypeRef` فعلاً اشاره‌گر به گرهٔ نحوی Type و یک محل رزروشدهٔ `shared_ptr<const semantics::Type>` دارد. هیچ کلاس Type یا الگوریتم Type Checking موقت تعریف نشده است؛ `resolved` فعلاً خالی است. مسئول Type می‌تواند این seam را با نوع مشترک جایگزین کند یا جدول `Node* → Type` خودش را روی `syntax` نگه دارد. امضاهای تمام اعلان‌های تابع باید با هم مقایسه شوند؛ Resolver فقط رابطهٔ نامی آن‌ها را برقرار کرده است.

### اتصال Diagnostic

همان `Diagnostic` موجود با سه فیلد انتهایی و پیش‌فرض توسعه یافته است: `severity`، `length` اختیاری و `has_location`. initializerهای قبلی همچنان معتبرند و چاپ عادی فاز اول تغییر نکرده است. Resolver برای توکن‌های واقعی شدت، فایل، خط، ستون و طول دقیق نام را ثبت می‌کند. اگر اطلاعات مکانی گم شده باشد، `has_location=false` و `length=nullopt` است؛ مصرف‌کننده نباید خط/ستون پیش‌فرض شیء Location را به‌عنوان دادهٔ واقعی نمایش دهد. JSON و ارتقای span پیام‌های قدیمی Lexer/Parser مسئول ماژول مشترک است.

### اتصال SourceRange

Parser فعلی SourceRange ندارد. قرارداد حداقلی `semantics::SourceRange` بازهٔ نیمه‌باز `[begin,end)` با offset بایتی است. EOF برای حوزهٔ سراسری پذیرفته می‌شود. ستون نیز مطابق Lexer بایتی است؛ tab یک ستون حساب می‌شود. مختصات Location باید از همان snapshot ورودی باشند؛ هنگام داشتن فقط خط/ستون از `positionInSource` استفاده کنید.

بازهٔ حوزهٔ تابع از شروع اعلان تا پایان بدنه است تا مکان پارامترها در header را هم پوشش دهد؛ بلوک اصلی حوزهٔ اضافه ایجاد نمی‌کند. `RangeProvider` برای Program، FuncDecl دارای بدنه، BlockStmt داخلی و Type مربوط به پروتوتایپ فراخوانی می‌شود.

`RangeProvider` منبع اصلی بازه‌هاست و پس از اضافه شدن SourceRange مشترک می‌تواند مستقیم از AST بخواند. `rangesFromTokens` فقط یک adapter موقت است: آکولادهای واقعی جفت‌شده را به BlockStmtهای موجود وصل می‌کند و header پروتوتایپ را تا سمی‌کالن واقعی می‌شناسد. چیزی به Parser اضافه نمی‌کند، scope از روی متن خارج AST نمی‌سازد و اطلاعات حذف‌شده را برنمی‌گرداند.

اگر حتی یک حوزهٔ ساخته‌شده فاقد بازه باشد، پرس‌وجوی موقعیتی nullopt/فهرست خالی برمی‌گرداند؛ انتخاب حدسی حوزهٔ سراسری ممنوع است. فراخواننده می‌تواند تا آماده شدن بازه‌ها از حوزهٔ مرتبط با گره و overload صریح استفاده کند. اگر Parser کل تابع را حذف کرده باشد، حتی این روش هم اطلاعات داخل تابع را ندارد.

نمونهٔ اتصال بدون تغییر CLI:

```cpp
Lexer lexer(source, filename);
auto tokens = lexer.scan();
Parser parser(tokens);
auto tree = parser.parse();
auto ranges = semantics::rangesFromTokens(*tree, tokens);
semantics::Resolver result(*tree, [&](const Node& n)
    -> std::optional<semantics::SourceRange> {
    auto found = ranges.find(&n);
    if (found == ranges.end()) return std::nullopt;
    return found->second;
});
auto position = semantics::positionInSource(source, filename, line, column);
if (position && result.positionQueriesAvailable()) {
    auto visible = result.visibleSymbols(*position);
    // Consumer builds completion or hover output from stable symbol IDs.
}
```

## AST ناقص و خطا

گرهٔ Error ایمن رد می‌شود، سایر خواهر/برادرهای معتبر تحلیل می‌شوند و وضعیت مسیر ناقص علامت می‌خورد. پس از Error، هشدار مقداردهی مبتنی بر اطلاعات حذف‌شده صادر نمی‌شود. پیام Unused برای حوزهٔ ناقص و اجداد آن سرکوب می‌شود؛ چون ممکن است خواندن متغیر در بخش حذف‌شده بوده باشد. این محافظه‌کاری ممکن است برخی هشدارها را حذف کند.

محدودیت قابل بازتولید Parser فعلی:

```bminor
main: function integer() = {
    x: integer = 1;
    pri
```

در مسیر فعلی Lexer → Parser کل تابع به Error تبدیل می‌شود؛ Resolver نمی‌تواند x را پیدا کند. آزمون `errorsAndStability` همین محدودیت واقعی را ثبت می‌کند. آزمون fixture جداگانه با Error در بلوک موجود، صرفاً قرارداد Resolver را بررسی می‌کند. اصلاح عمومی Parser برای حفظ تابع ناقص در این شاخه انجام نشده است.

## ساخت و آزمون

از ریشهٔ مخزن:

```sh
cmake -S . -B build/resolution
cmake --build build/resolution
ctest --test-dir build/resolution --output-on-failure
./build/resolution/resolver_tests
```

`resolver_tests` یک برنامهٔ assertion-based با شکست و exit code غیرصفر است. تست‌ها حتی در Release فعال می‌مانند. خروجی CLI اصلی همچنان فاز اول است؛ اجرای `bminor --check` را نباید تست semantic دانست.

برای بررسی حافظه در محیط سازگار:

```sh
cmake -S . -B build/resolution-sanitize \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build/resolution-sanitize
ctest --test-dir build/resolution-sanitize --output-on-failure
```

## تطبیق الزامات

| الزام | محل پیاده‌سازی | آزمون در resolver_tests.cpp |
|---|---|---|
| Symbol و هویت پایدار | resolver.hpp، deque و bindings | scopesAndBindings، errorsAndStability |
| حوزهٔ global، تابع، بلوک، پارامتر | makeScope، function، statement | scopesAndBindings، boundaryCases |
| جمع‌آوری و حل در دو گذر | سازندهٔ Resolver | functionsAndOrder |
| پروتوتایپ، تعریف، recursion و ترتیب اعلان | declare، lookup | functionsAndOrder |
| undefined، duplicate، shadowing | expression، declare | scopesAndBindings، functionsAndOrder |
| ثبت تمام استفاده‌های باقی‌مانده در AST | Reference، expression، target | scopesAndBindings، initialization |
| خواندن در برابر نوشتن و x++ | Access، target | initialization، boundaryCases |
| اعلان، انتساب، self-initializer | variable، expression | initialization، boundaryCases |
| if/else و return | Flow، merge، statement | initialization، boundaryCases |
| حلقه و short-circuit | statement، expression | initialization، boundaryCases |
| آرایه، global و پارامتر | variable، function، سازنده | initialization، scopesAndBindings |
| Unused پس از تحلیل | انتهای سازنده | initialization، errorsAndStability |
| دریافت نماد و حوزهٔ گره | symbolFor، scopeFor | scopesAndBindings، visibilityAndMetadata |
| visible symbols، shadowing، ترتیب قطعی | scopeAt، visibleSymbols | visibilityAndMetadata، boundaryCases |
| شدت و طول پیام و مکان ناموجود | Diagnostic، message | visibilityAndMetadata، boundaryCases |
| AST خطادار و ادامهٔ تحلیل | expression، incomplete_scopes | errorsAndStability |
| حفظ فاز اول | بدون تغییر Parser/Lexer/CLI | bminor_tests، valid_sample، invalid_sample |

تعداد خط یا کامیت معیار پوشش نیست. رفتار قابل مشاهدهٔ نمادها، پیام‌ها، ارجاع‌ها و پیشنهادهای قابل‌مشاهده مبنای assertionهاست.
