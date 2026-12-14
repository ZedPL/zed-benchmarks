/*
 * bddicken_levenshtein - Exact C reference matching https://github.com/bddicken/languages/tree/main/levenshtein
 *
 * Uses the exact 72-word corpus from bddicken/languages/levenshtein/levenshtein-words.txt
 * (embedded statically so file I/O is excluded from cold wall-clock timing, matching bddicken's
 * rule that read_words runs outside the timed distances() benchmark).
 *
 * Algorithm: Wagner-Fischer single-row O(min(m, n)) levenshtein_distance() + all-pairs distances().
 * Usage: bddicken_levenshtein [N]  (N = word count clamped to 2..=72, default 72 -> 554324)
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const CORPUS[72] = {
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
    "cccccccccccccccccccccccccccccccccccccccccccccccccccc",
    "ddddddddddddddd",
    "eeeeeeeeeeeeeeeee",
    "ffffffffffffff",
    "ggggggggggg",
    "hhhhhhhhhhhhhhhhhhhhhhhhhhhhh",
    "iiiiiiiiiiiiiiiiiiiiiiiiiiiii",
    "jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjj",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "llllllllllllllllllllllllllllllllllllllllllllll",
    "mmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm",
    "nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn",
    "ooooooooooooooooooooooooooooooooo",
    "pppppppppppppppppppppppppppppppppppppppppp",
    "qqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqq",
    "rrrrrrrrrrrrrrrrrrrrrrrrrrrrr",
    "ssssssssssssssssssssssssssssss",
    "tttttttttttttttttttttttttt",
    "uuuuuuuuuuuuuuuuuuuuuuuuu",
    "vvvvvvvvvvvvvvvvvvvvvvvvvvvvv",
    "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww",
    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
    "yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy",
    "zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz",
    "QWERTYUIOPASDFGHJKLZXCVBNMqwertyuiopasdfghjklzxcvbnm",
    "1234567890",
    "QWERTYUIOPASDFGHJKLZXCVBNMqwertyuiopasdfghjklzxcvbnm1234567890",
    "mnxbckfjquwhduywetdftfqrcfgzbxmcsdlsppweuouhftvjcsmnbsdvuqtfvcjbxmcnbkaoqwerpweiurigjhdf"
    "jbmsbjgqiuyeiruyoisbnsvuyfguweygrhoaiosjdkjhfbsjhdvfkqjnoi",
    "gaywgeudgaewytfvajsdvfjahsdvfjhsdfjhgsfjhqowiueryiuweytruiyytfyqvhgvzxncbsidfjdflsdfpwoe"
    "iriuwheuyfvydtvqyuygbhskdjfbkajbuywgduywegfvsnmwehriygwuerygwerdfjhsdfsdkfhbsjdhfjuavufy"
    "wefhuwlihfoqwehqrwheiruyuyqgruwieqrhsdjhfbjwhvdfisdufhikquhweifgbwfisdhfksjdhfiwuh",
    "ASDFHWERFIWSHHSDFJWERPWFOAHDSDFXMCVNWMERKJQEOQIWRUQIHJSBFSDFKJSDFOWIERIOU",
    "werkjhiauwryisydgcfkjsdfkjsjdhfguiyqgtfsdfSDGFDSFGwsrhqwigdeyiwefDFBdkqedfgdFHGHKJiFHTYR"
    "GFsefjhwhsgdfjhhjsdfDWEfsdfWEFfbgFGjYuioIOpvbnVBNSDFadfsSDFwegsdgfAWFDFGDFghjTyIGHJREGFs"
    "ddqwdsdfweaWQAZZSDGgnlpHmHJMgkOYUTDFGSFSDFSDFDHGDFGSDFDGRFjhbjshdgfjhgsdfSDGDFG",
    "kjsdfkhgwieyfguwsyefgsdfSDFGJSDAKFDSAFIRFYUDSFHSBVXCVBNMSDKFJWOYSDFHKADSDnfsdfjbjshdbfkw"
    "jbfksdbfhwbkyguygyfshbcdmnxbvcmnsdkfsdfsdflspflwoekorwueiruygwuygjshbvnbvzcjsuhfdiuhsdfg"
    "hkwjhdfiwegfjdhsgfbksjhfksdhgfhsdhfghfgfgfsjdjfhkwjehoueuq",
    "abcdefghijklmnopqrstuvwxyz",
    "thistringisnottoolong",
    "howcanwemakeabetterstringforcomparing",
    "absfeiihdkkeiurmnslkspoiqwrjlnjna",
    "jsfjlqpowiuewriugbsdmfasgdfqsfwwiewurmxbcaslkdjp",
    "qwerdsdftffygfuhbuhiok",
    "sfhdgafsdhafsdjaweqwueytuqwyefgagsdgfasdfajfgsieufowerpoafposdfmnxbcvjlkhhgdfkjasfguysdf"
    "uayfgjhvf",
    "ygiuwoqupqowei",
    "sjxvkzjha",
    "hfgauyiuyrwer",
    "sdf",
    "dsfgsdfdfg",
    "dfgdswefdsdgd",
    "ffhfghsdfghsdfeuryiwuyeriudhfmnsbmnbvsgdfkuweifgwefgisdgf",
    "sdfskdfhgksugfweriuwersdkfjbsewoir",
    "sfdqrieyft",
    "sdfnueyrtuwyerowierpoipmvmcxnvmnbsdnfbajeygruywgefugsdbaqwriuweuywiuyer",
    "dsfjgfuywegfugsufgqfgdjsdhfjhsdgfhsgdfiweoruoweruwer",
    "sdfhyairuywoerfuetuopiufudsvxcbvmsdflksfwpeoriiueief",
    "dsfygweurytwueyr",
    "sdfshfgwegfisfisdgfowuyeridfs",
    "sdfhsdfgsudyfguwyef",
    "sdfjsgdfysgdfuwgueyfs",
    "dfsgdfusgdfiweoriuwqoiru",
    "ygdifuwuoerupweurpquerowehmnxcbvmnxbvjcquqyerypeiproweur",
    "fhsdgfygsdfuygsudfgufrpesifgsdfshdfbuwyveugfud",
    "fefgiuyegsiufygdfigreoquyarcfdbnmnsbfdlsdfoiweprisdfqbyefg",
    "sdfugwuefgusdygfuygwdufytwuqytueryt",
    "efsgdvfuysgfdusydfuywguyeryoqurwreiueieieiiii",
    "ciladucljdamhnafrxyabwuihrusmthypjxormffegjwxioyztsdwqemzjdfpsbstscxpqfgliqtoezehopjtzbe"
    "kjvfghqxotwmpzoclmnwrmneiychsxxmgbaqnkywzuedcxsdrlqikzqlsrtlfmpkfqufpsbtpokecnyzfszcwlmw"
    "vxlsfasnnczokjvwkiveolmazdfpeqolyrxwmtypjehhmcvqdqemtyejtmsklrzfjtrrgikmxysresklrfrnajbr"
    "vnervinidqyzyhskidcbznfbqceuqzjtqblchbiksucagzdgfecifkuzicqudruyvqfvgpphdgbgpnqnezgnytnf"
    "zkukrixzhcrcqqsudhjepbubovjyzzuldkdhtdxdbosobyhwwoznxlkhvfehkcgbgayvfgnknpvjnkacsgrqibts"
    "tmdfhlsxtxxajxkfxuyazuhdcrtgcqwpxepyhbwvagvapjieblzcndfvccqfowcywzfjcvntcojgvnfdjlaildwd"
    "spavuuapzuogrhbbbxirslwoangzaazoxpifzonsxcxpyiyychflrngbptxpbkoylbyxmpbnflomqjseshsnkiag"
    "peoozqaciokvoylidkxbmsggbwvwsiftpxonegkehedndqklwqlrniynpsxqelgojeumiqzwpsbkxqyxucilxkns"
    "emdsqyzrnxunkfzddixoqypczwqyptzsanhpmukuakvsnm",
    "pcphdqvsypkrtdrapqgtqjmvglkhmagqicdybzkypoqizspklamubzprzlvtmxchmffbbzyjcwouilyjbgyjntfo"
    "ydqynskkasmgeyvgnftvuafygmkawjtnxobtqrfqlbfwxvcywriyqzbajprwppetwhittxosgbszjkyhzgikbvqx"
    "qjjzewamuytlhvcgieiplubnpytlyufgvcsnjqrrcoerfstuufhhnavguvidfhcgegwobhqlwoygkqsybdexebxu"
    "lsjaaytvoqczcbmgttrdzmxwcghnhvctglxdlyijvntmllpsxqondgedvqoxjrnuojxpjkzpqbzdtqmodcvfgwlr"
    "fsrvbcrsbbczmdfrckwayketmbonwuiyycdcarisadqfzqnndgczebayusocliunyvafzbbajpituggnunjyavmb"
    "wrtdzuhtwruaaopqtexttswganmeygnllslydgxvvucaduzlwcvunxcviylczdxvamgqhizamqieamelxxwqdsxb"
    "huxbonaxdqzwfhscfbbyiuyjrxljojbcpqulyyuwsaxlslndurxpqnwkmiurlxomabifjbvmcmhlsrwocplsiarl"
    "neumnuszbpcnzhwgnnacljcfeeqxhyzdpeqvtaeginolqasryjrqalzbmfixxluptzcvyjjethrmduvexirrbubt"
    "kjbvlpyfmmsbwrdxkwtmpxuvskynwukscubrqberfrohcv",
    "pbhtvthettcalymdulmwqdlaueoncapmivpqxrkwxftgfdieswqorpeioemdbyeottaaqykgusiytxyxcdasllsx"
    "sbghdxmltqlljyhwepujhfwwbrrnoldkffucjteyppxjekmnqisdpscvtjwsluqfmjiuccceajrfljnckacdcyja"
    "xatmvwhmdcchbjcstcqojfndazizyiaibgmxjrsqdtrfqewexbdqydkewtkjnucangkozhjzzhbyswyaetrefvqm"
    "hehegkipihtnxrnslunhilgguldgohhjpywioiyvlaeijsgxhzdwtppyxqfunacgwdrfbacclfdnjjuclwgnczro"
    "hzbvokvddjggevecbxrdtjzzecowrybrgkglklgsxsqqpmvqjmpujwicwwtnzeqbtltrhmscviynphrrbjomupuf"
    "txkztahusxqttoqfsbmfccuutmtjbxfpxychlprtusjtprvloiwxbaxrclocroawtyqrqpkneacgwlcfhmojnyqc"
    "kwuvyjtqnjulbxkauqlglbjgezpzepxxfprjnejzbrbhqvpcrnfqulqsygkgzrtltspneflnbgtoxjrsntxoonru"
    "zpiflkicnjxrzptlfhkdnxgyurpdcbnmtithjgefnctuifcevijjgxisoedsskmrlebkyspdlhomtkinvpmaxcwd"
    "fhruhsjicbngvuprexnjqsuipwkcxspyxebsjiufozlxsf",
    "tmnofufaswjqxgtgfikeynglcleewqeildlrxpvnbzzfhvxctvkezsizatjpyylxofxzqirqtbmolczugnwfzryu"
    "bpplgxtnxmwhuplmsnhuvpaglnmjwgczwvqituuwoptnwuicspomvabjfwwxigvoylxikvnoxclvsvllzbstlwdz"
    "pflpesnmnphkxgbbefugkjiljmibzyhsrhzjqampwxbbmqyxflxiddtapreugpapjgdcamddpazkiqscmdaexqrx"
    "xikmvorknolxrazllhydynlykfmomatgsvnzutqqitlhcgbtecnfvkxyplbtqfpqxqsdmoeozuyziqqjusaiqptz"
    "yqivxevmyljlmkxolnwotfcdxgpwddzvkjrzdtakpdcjfbjutlxvubhymgtgworvhtcrqkydokmiicytcoyadoqv"
    "wrbdvaaytomblkgmrbvkorxuvuekhmcxtidikqmtqqjuvgdnfoggzfwbbhyiapwxvitmpzjfkkiacclhllcyfyfi"
    "vgmakjvwiyilnamdjviqpzzljijmazdtpvfkzzqwcosrccefejvucrajvgsdfmtwsmafzsphpabwagogrmgmedfh"
    "ythkrbgcmgwiifpepdauzvzsudytbglakwjdvmuhbtxmdlgzqngufgsexryvsognovsnbrdmbxgzgqehzqcvcfbq"
    "eznqdoldjikbrvwzyhubipxcbznkcvnlktlmqxtqpwdbbw",
    "sueqlxtargptilfhfwdcvfbewyqmgvuhefcmitjpqwknqmettwqmhgkszucrnwnxlnjeudtpepklpzkhcxstaghu"
    "zvykxqocjgsdusnpujtjfeshwhfmjroxouvvqdejyjsinwcmucgluyuzvqcrszwnbcqpnbuxvyvxldlrqecycyoh"
    "pmulguywwrjcqerqiazhghmwinthjbuvoipgnhqdyuaiattijqzihdghzlehzcilhujhscpuppdotiqcydqwjisj"
    "vkhtvualxdrypdbjpldvkaebrvpilmoilkpfvvkttxasjatcirjznntituxwvnmhayeckjhtoaejcnkgotysmyje"
    "wzqlqkmmgfutpuwrnvdfdcamanecphrnwosijtowzomhhluguqauwfujopedkvenblzzwisrqxdfoztkkljouiej"
    "lioufhcrheuujawqmxjlluakawpetpdaxqqcaizvwzhnytncjyxsynsegjtwlindylonojxwcfroeeiqrouycguw"
    "gtnthidrhcztpvvewuayxwwrjcignlnpfvncfwokvgamoecridvaptzrprutcmhsrjtbfgnfarysgpjcfenyonef"
    "ehsbyjqwkijgosjhvwxzcwsheulxqudrqbitqpgufisgxcvbrffgkiyzghzdcxtvjfhankpalkkoamgsubfqxddv"
    "wiupuofycrmyqerzbweodhprsnmspapjvzpmohmbkijroz",
    "vhxpeznjfrcwyswvxrwazkvjxkunixmudldkkjgrjrwbqostdbaonkmxchumktykulyyqecwoohmgkmqtuqyducg"
    "cylkdugauzqldpalqhtyozoldpmquhfqyzxqxhswyvsbhckshilzkaqdvxcuirdybrjwfwocegpgqzasyjkmjwrr"
    "xngtpmqyiyhynbpbvycrdcbmvzwftkyimtcutvgnhevscqwrnbnvqgfmaztcigmiqmzhbwqkjpleermdbmyotgkm"
    "hqokyeknloaepabcrtvxnfbsqpqkpqljpkgdwqbpkrpgnxouyhcsxazgjvwihoznjwsbtxufxcihghwwnxhljode"
    "ywuokwygorgnrcpqecyyhdxnypxgblyprbrapkxpkcjtiphpiezfbhkqmhxzxtmvovoqssyhzqtostxhtvcwyetu"
    "cmxsfczzaowcbsqxlvswztcqrqdnsqetrinsqipbhsgwubfnejrwhwbyahcleifbfvbthedusbefvfhihsxijurr"
    "landabevtipeimoorhaxqimsplpzxitkumgtxpezzjxvmgephxdutvjllgimnhphonbcyrfntrzvdkngzfqtzrze"
    "bcggptzmwkymgdpfeivullhzoqrzktceeqiwvhyamjkhvkpikieerojzigylgiejqsynqvmwdezlrkgapkvwdvom"
    "qulmeadppipwcmuegeihffqkxxzfwybgpojytvzzswfawr",
    "ixpkdqwocicgzcarndasnegozvshxsoquqoemdzecgbeckejhdpzptojpmbvgakalminrvyqygtrxoasskmjzyqo"
    "nqgbjayusqpluakexoibnlktzxyivwrxvxvtotbnbqmxbjgzuzrzksmicxhzfoftpjakcskozlkhzectlzvdezbl"
    "xyespmxtrtowjdzzkiohebrhqpfbwojbtecaqhvqpqqfxxtiehnncrbrgykxjjajanxrctamzthwfmyvamczexle"
    "rtxzycdsgpauexfwwcuamjgsncinddvcmjoykpvmfloqvptpsnogojicmlygtvgffqoyzkwrjxtjufalfichgpvr"
    "nexwnlgxnmohaxpzqyrcdntltmijbkcaxzgmwmijtmfwnfedihjfzzzbqnemtozymeeiotwykqorbsbmkmuypguu"
    "gnfalywciyjkdaicapgmzrmpsxpfkuvfsivpcgxcyqtjbzpgkzlwvfrmakortuoxhyjkuawkkecrmapzzajoaitv"
    "rutbhphvanuirvmbfzhewwcnokyvsknmzwstlxyyicmscyczwcotnayowjqjdstkpquobridaychqbigcgdfjpke"
    "fdseupllfobwmavfrdafyfhzbsengmvzinnxhgwxqnfwukygdevlhhuyeurgaoktnrhhelbwtmsefcikfzanwgyc"
    "nexjmmjbdlybgxkdguiswzfksifgveynmbdyxgmfanfttn",
    "tfcqwrvhrytzgzadhrlueoknkqscfcgdknrrcwhenafvvzrnurzousdxuddwxlmgtcvazicuhhqpgyommceoumck"
    "jwpaernntgmhfdmglfzhkbexcudjwlrlgcspxzfqcqfevnynxbflfajelcwffycuooaegjvpfrfdezppucqdzibr"
    "nfkdsmnckwnuryzzuupfjfsbkmotggjddxztilwfyhmvjwvslosfiofqpvpmxhxnrmutqznhssusueourmzhyiyh"
    "bpsmhpgcgtsjrklsjwdfzexrajvmtzrkgduywhumarkfbhrlksvoazelnxrshwugkokvabvkpwqgjourlkojfblp"
    "mmuxnwwqolyiybulbpxgqdwqnanednwzeaqmmlryjypecbtwwzfgffnqrwywxdltjnzamgngpfglqukehfdhavhl"
    "acrvdbzalmceaipzgyxsdqwkvnfsrkgxoeasmidghrfwnewivgyzulgaftodfuxuubxbeeyjdgdrwuwnutflotxx"
    "hwmhwihrilgxcakuvzirlvdugxrcvdmpkcvshnfpqaunsdmwescckmozdsdtyswzctfutobkhkpnrjhoslxubweg"
    "hlfjpgktpblasfnsidqmjdkgpzfjppbwzvrjudptfjqsxgsxurxgxqraunmfertruiwnowwcnparespordbzcoav"
    "ocecygnkmuoyqolsvvmhxqozcwmgfnrmaijpsoikhhzfqz",
    "ycdfawqbganngifiqginmknsonjizzeppjfgpdzcsfncqyzegepxczrgmoraptlwjorcgcnotcsttahcejmfepyq"
    "pmxsyqbbtdwgjbhmmvpdhvjuqtvmtlcalhqzyycceqkmjymgjxgswljpszsahcnkouzryjhooznaiwyncjurhfmt"
    "bjkuwchxrbhcxynfclaziwrabdhugsvxxpbxhbgkguexkwvngkfwqbwzanwseyhxbeejprrfgwptovfrdzksexsc"
    "vdchknpsohugtgtiaqqkhqzpbcgcpsbxqyrrojvvdfjuojwqqubeuqkietusfpqahpetfrzpgkndvvmlgajmmagv"
    "uqgujhjauzhxswaegimzbtvlzsztuwcrltsgwqzghfeamdvithfrvcntuvxknvkemnfreeubdmbtexwxjrmlyirc"
    "uhihmocyyadxauwfhpcvmtndqfgdphxnreriacmlqqopdvitwnpybokpbuprvmyelrxhfvathqjcomysbcftmvba"
    "sdkkfjiimxyvcbwwdjbsqfamegtyvltrvdqgwekvqejceugavjgdztmdcjaughyxshvgmtlmynqberigkbayywch"
    "usuztneuxcthctgabgdmagdlokzsyyiuflllnajfqfgjleuenasbgnygfaebplxgmniqgucammqqeudxuamriowt"
    "jjjbppbebfubtzgskjxawkuzvnwborjtchuadrwwoqiyua"
};

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static int levenshtein_distance(const char *s1, const char *s2) {
    int l1 = (int)strlen(s1);
    int l2 = (int)strlen(s2);
    const char *short_s = (l1 <= l2) ? s1 : s2;
    const char *long_s = (l1 <= l2) ? s2 : s1;
    int m = (l1 <= l2) ? l1 : l2;
    int n = (l1 <= l2) ? l2 : l1;
    if (m == 0) {
        return n;
    }

    int *row = (int *)malloc((size_t)(m + 1) * sizeof(int));
    if (!row) {
        abort();
    }
    for (int j = 0; j <= m; j++) {
        row[j] = j;
    }

    for (int i = 0; i < n; i++) {
        unsigned char ci = (unsigned char)long_s[i];
        int prev_diag = row[0];
        int left = i + 1;
        row[0] = left;
        for (int j = 0; j < m; j++) {
            int up = row[j + 1];
            int sub = prev_diag + ((unsigned char)short_s[j] != ci);
            int del_ins = (up < left ? up : left) + 1;
            int cell = (del_ins < sub) ? del_ins : sub;
            row[j + 1] = cell;
            prev_diag = up;
            left = cell;
        }
    }

    int dist = row[m];
    free(row);
    return dist;
}

int main(int argc, char **argv) {
    int count = (argc > 1) ? atoi(argv[1]) : 72;
    if (count < 2) count = 2;
    if (count > 72) count = 72;

    int pair_count = (count * (count - 1)) / 2;
    int64_t *dists = (int64_t *)malloc((size_t)pair_count * sizeof(int64_t));
    if (!dists) return 1;

    int idx = 0;
    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            dists[idx++] = levenshtein_distance(CORPUS[i], CORPUS[j]);
        }
    }

    int64_t sum = 0;
    for (int i = 0; i < pair_count; i++) {
        sum += dists[i];
    }
    printf("%lld\n", (long long)sum);
    free(dists);
    return 0;
}
