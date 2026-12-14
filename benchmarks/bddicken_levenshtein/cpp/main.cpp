// bddicken_levenshtein - Exact C++ reference matching https://github.com/bddicken/languages/tree/main/levenshtein
//
// Single-row Wagner-Fischer O(min(m, n)) levenshtein_distance() + all-pairs distances() over the 72-word corpus.
// Usage: bddicken_levenshtein [N] (default N = 72 -> 554324)
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kCorpus[72] = {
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
    "mnxbckfjquwhduywetdftfqrcfgzbxmcsdlsppweuouhftvjcsmnbsdvuqtfvcjbxmcnbkaoqwerpweiurigjh"
    "dfjbmsbjgqiuyeiruyoisbnsvuyfguweygrhoaiosjdkjhfbsjhdvfkqjnoi",
    "gaywgeudgaewytfvajsdvfjahsdvfjhsdfjhgsfjhqowiueryiuweytruiyytfyqvhgvzxncbsidfjdflsdfpw"
    "oeiriuwheuyfvydtvqyuygbhskdjfbkajbuywgduywegfvsnmwehriygwuerygwerdfjhsdfsdkfhbsjdhfjua"
    "vufywefhuwlihfoqwehqrwheiruyuyqgruwieqrhsdjhfbjwhvdfisdufhikquhweifgbwfisdhfksjdhfiwuh",
    "ASDFHWERFIWSHHSDFJWERPWFOAHDSDFXMCVNWMERKJQEOQIWRUQIHJSBFSDFKJSDFOWIERIOU",
    "werkjhiauwryisydgcfkjsdfkjsjdhfguiyqgtfsdfSDGFDSFGwsrhqwigdeyiwefDFBdkqedfgdFHGHKJiFHT"
    "YRGFsefjhwhsgdfjhhjsdfDWEfsdfWEFfbgFGjYuioIOpvbnVBNSDFadfsSDFwegsdgfAWFDFGDFghjTyIGHJR"
    "EGFsddqwdsdfweaWQAZZSDGgnlpHmHJMgkOYUTDFGSFSDFSDFDHGDFGSDFDGRFjhbjshdgfjhgsdfSDGDFG",
    "kjsdfkhgwieyfguwsyefgsdfSDFGJSDAKFDSAFIRFYUDSFHSBVXCVBNMSDKFJWOYSDFHKADSDnfsdfjbjshdbf"
    "kwjbfksdbfhwbkyguygyfshbcdmnxbvcmnsdkfsdfsdflspflwoekorwueiruygwuygjshbvnbvzcjsuhfdiuh"
    "sdfghkwjhdfiwegfjdhsgfbksjhfksdhgfhsdhfghfgfgfsjdjfhkwjehoueuq",
    "abcdefghijklmnopqrstuvwxyz",
    "thistringisnottoolong",
    "howcanwemakeabetterstringforcomparing",
    "absfeiihdkkeiurmnslkspoiqwrjlnjna",
    "jsfjlqpowiuewriugbsdmfasgdfqsfwwiewurmxbcaslkdjp",
    "qwerdsdftffygfuhbuhiok",
    "sfhdgafsdhafsdjaweqwueytuqwyefgagsdgfasdfajfgsieufowerpoafposdfmnxbcvjlkhhgdfkjasfguys"
    "dfuayfgjhvf",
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
    "ciladucljdamhnafrxyabwuihrusmthypjxormffegjwxioyztsdwqemzjdfpsbstscxpqfgliqtoezehopjtz"
    "bekjvfghqxotwmpzoclmnwrmneiychsxxmgbaqnkywzuedcxsdrlqikzqlsrtlfmpkfqufpsbtpokecnyzfszc"
    "wlmwvxlsfasnnczokjvwkiveolmazdfpeqolyrxwmtypjehhmcvqdqemtyejtmsklrzfjtrrgikmxysresklrf"
    "rnajbrvnervinidqyzyhskidcbznfbqceuqzjtqblchbiksucagzdgfecifkuzicqudruyvqfvgpphdgbgpnqn"
    "ezgnytnfzkukrixzhcrcqqsudhjepbubovjyzzuldkdhtdxdbosobyhwwoznxlkhvfehkcgbgayvfgnknpvjnk"
    "acsgrqibtstmdfhlsxtxxajxkfxuyazuhdcrtgcqwpxepyhbwvagvapjieblzcndfvccqfowcywzfjcvntcojg"
    "vnfdjlaildwdspavuuapzuogrhbbbxirslwoangzaazoxpifzonsxcxpyiyychflrngbptxpbkoylbyxmpbnfl"
    "omqjseshsnkiagpeoozqaciokvoylidkxbmsggbwvwsiftpxonegkehedndqklwqlrniynpsxqelgojeumiqzw"
    "psbkxqyxucilxknsemdsqyzrnxunkfzddixoqypczwqyptzsanhpmukuakvsnm",
    "pcphdqvsypkrtdrapqgtqjmvglkhmagqicdybzkypoqizspklamubzprzlvtmxchmffbbzyjcwouilyjbgyjnt"
    "foydqynskkasmgeyvgnftvuafygmkawjtnxobtqrfqlbfwxvcywriyqzbajprwppetwhittxosgbszjkyhzgik"
    "bvqxqjjzewamuytlhvcgieiplubnpytlyufgvcsnjqrrcoerfstuufhhnavguvidfhcgegwobhqlwoygkqsybd"
    "exebxulsjaaytvoqczcbmgttrdzmxwcghnhvctglxdlyijvntmllpsxqondgedvqoxjrnuojxpjkzpqbzdtqmo"
    "dcvfgwlrfsrvbcrsbbczmdfrckwayketmbonwuiyycdcarisadqfzqnndgczebayusocliunyvafzbbajpitug"
    "gnunjyavmbwrtdzuhtwruaaopqtexttswganmeygnllslydgxvvucaduzlwcvunxcviylczdxvamgqhizamqie"
    "amelxxwqdsxbhuxbonaxdqzwfhscfbbyiuyjrxljojbcpqulyyuwsaxlslndurxpqnwkmiurlxomabifjbvmcm"
    "hlsrwocplsiarlneumnuszbpcnzhwgnnacljcfeeqxhyzdpeqvtaeginolqasryjrqalzbmfixxluptzcvyjje"
    "thrmduvexirrbubtkjbvlpyfmmsbwrdxkwtmpxuvskynwukscubrqberfrohcv",
    "pbhtvthettcalymdulmwqdlaueoncapmivpqxrkwxftgfdieswqorpeioemdbyeottaaqykgusiytxyxcdasll"
    "sxsbghdxmltqlljyhwepujhfwwbrrnoldkffucjteyppxjekmnqisdpscvtjwsluqfmjiuccceajrfljnckacd"
    "cyjaxatmvwhmdcchbjcstcqojfndazizyiaibgmxjrsqdtrfqewexbdqydkewtkjnucangkozhjzzhbyswyaet"
    "refvqmhehegkipihtnxrnslunhilgguldgohhjpywioiyvlaeijsgxhzdwtppyxqfunacgwdrfbacclfdnjjuc"
    "lwgnczrohzbvokvddjggevecbxrdtjzzecowrybrgkglklgsxsqqpmvqjmpujwicwwtnzeqbtltrhmscviynph"
    "rrbjomupuftxkztahusxqttoqfsbmfccuutmtjbxfpxychlprtusjtprvloiwxbaxrclocroawtyqrqpkneacg"
    "wlcfhmojnyqckwuvyjtqnjulbxkauqlglbjgezpzepxxfprjnejzbrbhqvpcrnfqulqsygkgzrtltspneflnbg"
    "toxjrsntxoonruzpiflkicnjxrzptlfhkdnxgyurpdcbnmtithjgefnctuifcevijjgxisoedsskmrlebkyspd"
    "lhomtkinvpmaxcwdfhruhsjicbngvuprexnjqsuipwkcxspyxebsjiufozlxsf",
    "tmnofufaswjqxgtgfikeynglcleewqeildlrxpvnbzzfhvxctvkezsizatjpyylxofxzqirqtbmolczugnwfzr"
    "yubpplgxtnxmwhuplmsnhuvpaglnmjwgczwvqituuwoptnwuicspomvabjfwwxigvoylxikvnoxclvsvllzbst"
    "lwdzpflpesnmnphkxgbbefugkjiljmibzyhsrhzjqampwxbbmqyxflxiddtapreugpapjgdcamddpazkiqscmd"
    "aexqrxxikmvorknolxrazllhydynlykfmomatgsvnzutqqitlhcgbtecnfvkxyplbtqfpqxqsdmoeozuyziqqj"
    "usaiqptzyqivxevmyljlmkxolnwotfcdxgpwddzvkjrzdtakpdcjfbjutlxvubhymgtgworvhtcrqkydokmiic"
    "ytcoyadoqvwrbdvaaytomblkgmrbvkorxuvuekhmcxtidikqmtqqjuvgdnfoggzfwbbhyiapwxvitmpzjfkkia"
    "cclhllcyfyfivgmakjvwiyilnamdjviqpzzljijmazdtpvfkzzqwcosrccefejvucrajvgsdfmtwsmafzsphpa"
    "bwagogrmgmedfhythkrbgcmgwiifpepdauzvzsudytbglakwjdvmuhbtxmdlgzqngufgsexryvsognovsnbrdm"
    "bxgzgqehzqcvcfbqeznqdoldjikbrvwzyhubipxcbznkcvnlktlmqxtqpwdbbw",
    "sueqlxtargptilfhfwdcvfbewyqmgvuhefcmitjpqwknqmettwqmhgkszucrnwnxlnjeudtpepklpzkhcxstag"
    "huzvykxqocjgsdusnpujtjfeshwhfmjroxouvvqdejyjsinwcmucgluyuzvqcrszwnbcqpnbuxvyvxldlrqecy"
    "cyohpmulguywwrjcqerqiazhghmwinthjbuvoipgnhqdyuaiattijqzihdghzlehzcilhujhscpuppdotiqcyd"
    "qwjisjvkhtvualxdrypdbjpldvkaebrvpilmoilkpfvvkttxasjatcirjznntituxwvnmhayeckjhtoaejcnkg"
    "otysmyjewzqlqkmmgfutpuwrnvdfdcamanecphrnwosijtowzomhhluguqauwfujopedkvenblzzwisrqxdfoz"
    "tkkljouiejlioufhcrheuujawqmxjlluakawpetpdaxqqcaizvwzhnytncjyxsynsegjtwlindylonojxwcfro"
    "eeiqrouycguwgtnthidrhcztpvvewuayxwwrjcignlnpfvncfwokvgamoecridvaptzrprutcmhsrjtbfgnfar"
    "ysgpjcfenyonefehsbyjqwkijgosjhvwxzcwsheulxqudrqbitqpgufisgxcvbrffgkiyzghzdcxtvjfhankpa"
    "lkkoamgsubfqxddvwiupuofycrmyqerzbweodhprsnmspapjvzpmohmbkijroz",
    "vhxpeznjfrcwyswvxrwazkvjxkunixmudldkkjgrjrwbqostdbaonkmxchumktykulyyqecwoohmgkmqtuqydu"
    "cgcylkdugauzqldpalqhtyozoldpmquhfqyzxqxhswyvsbhckshilzkaqdvxcuirdybrjwfwocegpgqzasyjkm"
    "jwrrxngtpmqyiyhynbpbvycrdcbmvzwftkyimtcutvgnhevscqwrnbnvqgfmaztcigmiqmzhbwqkjpleermdbm"
    "yotgkmhqokyeknloaepabcrtvxnfbsqpqkpqljpkgdwqbpkrpgnxouyhcsxazgjvwihoznjwsbtxufxcihghww"
    "nxhljodeywuokwygorgnrcpqecyyhdxnypxgblyprbrapkxpkcjtiphpiezfbhkqmhxzxtmvovoqssyhzqtost"
    "xhtvcwyetucmxsfczzaowcbsqxlvswztcqrqdnsqetrinsqipbhsgwubfnejrwhwbyahcleifbfvbthedusbef"
    "vfhihsxijurrlandabevtipeimoorhaxqimsplpzxitkumgtxpezzjxvmgephxdutvjllgimnhphonbcyrfntr"
    "zvdkngzfqtzrzebcggptzmwkymgdpfeivullhzoqrzktceeqiwvhyamjkhvkpikieerojzigylgiejqsynqvmw"
    "dezlrkgapkvwdvomqulmeadppipwcmuegeihffqkxxzfwybgpojytvzzswfawr",
    "ixpkdqwocicgzcarndasnegozvshxsoquqoemdzecgbeckejhdpzptojpmbvgakalminrvyqygtrxoasskmjzy"
    "qonqgbjayusqpluakexoibnlktzxyivwrxvxvtotbnbqmxbjgzuzrzksmicxhzfoftpjakcskozlkhzectlzvd"
    "ezblxyespmxtrtowjdzzkiohebrhqpfbwojbtecaqhvqpqqfxxtiehnncrbrgykxjjajanxrctamzthwfmyvam"
    "czexlertxzycdsgpauexfwwcuamjgsncinddvcmjoykpvmfloqvptpsnogojicmlygtvgffqoyzkwrjxtjufal"
    "fichgpvrnexwnlgxnmohaxpzqyrcdntltmijbkcaxzgmwmijtmfwnfedihjfzzzbqnemtozymeeiotwykqorbs"
    "bmkmuypguugnfalywciyjkdaicapgmzrmpsxpfkuvfsivpcgxcyqtjbzpgkzlwvfrmakortuoxhyjkuawkkecr"
    "mapzzajoaitvrutbhphvanuirvmbfzhewwcnokyvsknmzwstlxyyicmscyczwcotnayowjqjdstkpquobriday"
    "chqbigcgdfjpkefdseupllfobwmavfrdafyfhzbsengmvzinnxhgwxqnfwukygdevlhhuyeurgaoktnrhhelbw"
    "tmsefcikfzanwgycnexjmmjbdlybgxkdguiswzfksifgveynmbdyxgmfanfttn",
    "tfcqwrvhrytzgzadhrlueoknkqscfcgdknrrcwhenafvvzrnurzousdxuddwxlmgtcvazicuhhqpgyommceoum"
    "ckjwpaernntgmhfdmglfzhkbexcudjwlrlgcspxzfqcqfevnynxbflfajelcwffycuooaegjvpfrfdezppucqd"
    "zibrnfkdsmnckwnuryzzuupfjfsbkmotggjddxztilwfyhmvjwvslosfiofqpvpmxhxnrmutqznhssusueourm"
    "zhyiyhbpsmhpgcgtsjrklsjwdfzexrajvmtzrkgduywhumarkfbhrlksvoazelnxrshwugkokvabvkpwqgjour"
    "lkojfblpmmuxnwwqolyiybulbpxgqdwqnanednwzeaqmmlryjypecbtwwzfgffnqrwywxdltjnzamgngpfglqu"
    "kehfdhavhlacrvdbzalmceaipzgyxsdqwkvnfsrkgxoeasmidghrfwnewivgyzulgaftodfuxuubxbeeyjdgdr"
    "wuwnutflotxxhwmhwihrilgxcakuvzirlvdugxrcvdmpkcvshnfpqaunsdmwescckmozdsdtyswzctfutobkhk"
    "pnrjhoslxubweghlfjpgktpblasfnsidqmjdkgpzfjppbwzvrjudptfjqsxgsxurxgxqraunmfertruiwnowwc"
    "nparespordbzcoavocecygnkmuoyqolsvvmhxqozcwmgfnrmaijpsoikhhzfqz",
    "ycdfawqbganngifiqginmknsonjizzeppjfgpdzcsfncqyzegepxczrgmoraptlwjorcgcnotcsttahcejmfep"
    "yqpmxsyqbbtdwgjbhmmvpdhvjuqtvmtlcalhqzyycceqkmjymgjxgswljpszsahcnkouzryjhooznaiwyncjur"
    "hfmtbjkuwchxrbhcxynfclaziwrabdhugsvxxpbxhbgkguexkwvngkfwqbwzanwseyhxbeejprrfgwptovfrdz"
    "ksexscvdchknpsohugtgtiaqqkhqzpbcgcpsbxqyrrojvvdfjuojwqqubeuqkietusfpqahpetfrzpgkndvvml"
    "gajmmagvuqgujhjauzhxswaegimzbtvlzsztuwcrltsgwqzghfeamdvithfrvcntuvxknvkemnfreeubdmbtex"
    "wxjrmlyircuhihmocyyadxauwfhpcvmtndqfgdphxnreriacmlqqopdvitwnpybokpbuprvmyelrxhfvathqjc"
    "omysbcftmvbasdkkfjiimxyvcbwwdjbsqfamegtyvltrvdqgwekvqejceugavjgdztmdcjaughyxshvgmtlmyn"
    "qberigkbayywchusuztneuxcthctgabgdmagdlokzsyyiuflllnajfqfgjleuenasbgnygfaebplxgmniqguca"
    "mmqqeudxuamriowtjjjbppbebfubtzgskjxawkuzvnwborjtchuadrwwoqiyua",
};

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
int levenshtein_distance(std::string_view s1, std::string_view s2) {
    std::string_view short_s = (s1.size() <= s2.size()) ? s1 : s2;
    std::string_view long_s = (s1.size() <= s2.size()) ? s2 : s1;
    const int m = static_cast<int>(short_s.size());
    const int n = static_cast<int>(long_s.size());
    if (m == 0) {
        return n;
    }

    std::vector<int> row(static_cast<std::size_t>(m) + 1);
    for (int j = 0; j <= m; j++) {
        row[static_cast<std::size_t>(j)] = j;
    }

    int *const r = row.data();
    for (int i = 0; i < n; i++) {
        const unsigned char ci = static_cast<unsigned char>(long_s[static_cast<std::size_t>(i)]);
        int prev_diag = r[0];
        int left = i + 1;
        r[0] = left;
        for (int j = 0; j < m; j++) {
            const int up = r[j + 1];
            const int sub = prev_diag + (static_cast<unsigned char>(short_s[static_cast<std::size_t>(j)]) != ci);
            const int del_ins = (up < left ? up : left) + 1;
            const int cell = (del_ins < sub) ? del_ins : sub;
            r[j + 1] = cell;
            prev_diag = up;
            left = cell;
        }
    }
    return r[m];
}

}  // namespace

int main(int argc, char **argv) {
    int count = (argc > 1) ? std::atoi(argv[1]) : 72;
    if (count < 2) {
        count = 2;
    }
    if (count > 72) {
        count = 72;
    }

    std::vector<std::int64_t> dists;
    dists.reserve(static_cast<std::size_t>((count * (count - 1)) / 2));
    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            dists.push_back(levenshtein_distance(kCorpus[i], kCorpus[j]));
        }
    }

    std::int64_t sum = 0;
    for (std::int64_t d : dists) {
        sum += d;
    }
    std::printf("%lld\n", static_cast<long long>(sum));
    return 0;
}
