"""bddicken_levenshtein - Exact Python reference matching
https://github.com/bddicken/languages/tree/main/levenshtein

Single-row Wagner-Fischer O(min(m, n)) levenshtein_distance() + all-pairs distances() over the 72-word corpus.
Usage: python3 main.py [N] (default N = 72 -> 554324)
"""
import sys

CORPUS: tuple[str, ...] = (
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
    (
        "mnxbckfjquwhduywetdftfqrcfgzbxmcsdlsppweuouhftvjcsmnbsdvuqtfvcjbxmcnbkaoqwerpweiurigjh"
        "dfjbmsbjgqiuyeiruyoisbnsvuyfguweygrhoaiosjdkjhfbsjhdvfkqjnoi"
    ),
    (
        "gaywgeudgaewytfvajsdvfjahsdvfjhsdfjhgsfjhqowiueryiuweytruiyytfyqvhgvzxncbsidfjdflsdfpw"
        "oeiriuwheuyfvydtvqyuygbhskdjfbkajbuywgduywegfvsnmwehriygwuerygwerdfjhsdfsdkfhbsjdhfjua"
        "vufywefhuwlihfoqwehqrwheiruyuyqgruwieqrhsdjhfbjwhvdfisdufhikquhweifgbwfisdhfksjdhfiwuh"
    ),
    "ASDFHWERFIWSHHSDFJWERPWFOAHDSDFXMCVNWMERKJQEOQIWRUQIHJSBFSDFKJSDFOWIERIOU",
    (
        "werkjhiauwryisydgcfkjsdfkjsjdhfguiyqgtfsdfSDGFDSFGwsrhqwigdeyiwefDFBdkqedfgdFHGHKJiFHT"
        "YRGFsefjhwhsgdfjhhjsdfDWEfsdfWEFfbgFGjYuioIOpvbnVBNSDFadfsSDFwegsdgfAWFDFGDFghjTyIGHJR"
        "EGFsddqwdsdfweaWQAZZSDGgnlpHmHJMgkOYUTDFGSFSDFSDFDHGDFGSDFDGRFjhbjshdgfjhgsdfSDGDFG"
    ),
    (
        "kjsdfkhgwieyfguwsyefgsdfSDFGJSDAKFDSAFIRFYUDSFHSBVXCVBNMSDKFJWOYSDFHKADSDnfsdfjbjshdbf"
        "kwjbfksdbfhwbkyguygyfshbcdmnxbvcmnsdkfsdfsdflspflwoekorwueiruygwuygjshbvnbvzcjsuhfdiuh"
        "sdfghkwjhdfiwegfjdhsgfbksjhfksdhgfhsdhfghfgfgfsjdjfhkwjehoueuq"
    ),
    "abcdefghijklmnopqrstuvwxyz",
    "thistringisnottoolong",
    "howcanwemakeabetterstringforcomparing",
    "absfeiihdkkeiurmnslkspoiqwrjlnjna",
    "jsfjlqpowiuewriugbsdmfasgdfqsfwwiewurmxbcaslkdjp",
    "qwerdsdftffygfuhbuhiok",
    (
        "sfhdgafsdhafsdjaweqwueytuqwyefgagsdgfasdfajfgsieufowerpoafposdfmnxbcvjlkhhgdfkjasfguys"
        "dfuayfgjhvf"
    ),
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
    (
        "ciladucljdamhnafrxyabwuihrusmthypjxormffegjwxioyztsdwqemzjdfpsbstscxpqfgliqtoezehopjtz"
        "bekjvfghqxotwmpzoclmnwrmneiychsxxmgbaqnkywzuedcxsdrlqikzqlsrtlfmpkfqufpsbtpokecnyzfszc"
        "wlmwvxlsfasnnczokjvwkiveolmazdfpeqolyrxwmtypjehhmcvqdqemtyejtmsklrzfjtrrgikmxysresklrf"
        "rnajbrvnervinidqyzyhskidcbznfbqceuqzjtqblchbiksucagzdgfecifkuzicqudruyvqfvgpphdgbgpnqn"
        "ezgnytnfzkukrixzhcrcqqsudhjepbubovjyzzuldkdhtdxdbosobyhwwoznxlkhvfehkcgbgayvfgnknpvjnk"
        "acsgrqibtstmdfhlsxtxxajxkfxuyazuhdcrtgcqwpxepyhbwvagvapjieblzcndfvccqfowcywzfjcvntcojg"
        "vnfdjlaildwdspavuuapzuogrhbbbxirslwoangzaazoxpifzonsxcxpyiyychflrngbptxpbkoylbyxmpbnfl"
        "omqjseshsnkiagpeoozqaciokvoylidkxbmsggbwvwsiftpxonegkehedndqklwqlrniynpsxqelgojeumiqzw"
        "psbkxqyxucilxknsemdsqyzrnxunkfzddixoqypczwqyptzsanhpmukuakvsnm"
    ),
    (
        "pcphdqvsypkrtdrapqgtqjmvglkhmagqicdybzkypoqizspklamubzprzlvtmxchmffbbzyjcwouilyjbgyjnt"
        "foydqynskkasmgeyvgnftvuafygmkawjtnxobtqrfqlbfwxvcywriyqzbajprwppetwhittxosgbszjkyhzgik"
        "bvqxqjjzewamuytlhvcgieiplubnpytlyufgvcsnjqrrcoerfstuufhhnavguvidfhcgegwobhqlwoygkqsybd"
        "exebxulsjaaytvoqczcbmgttrdzmxwcghnhvctglxdlyijvntmllpsxqondgedvqoxjrnuojxpjkzpqbzdtqmo"
        "dcvfgwlrfsrvbcrsbbczmdfrckwayketmbonwuiyycdcarisadqfzqnndgczebayusocliunyvafzbbajpitug"
        "gnunjyavmbwrtdzuhtwruaaopqtexttswganmeygnllslydgxvvucaduzlwcvunxcviylczdxvamgqhizamqie"
        "amelxxwqdsxbhuxbonaxdqzwfhscfbbyiuyjrxljojbcpqulyyuwsaxlslndurxpqnwkmiurlxomabifjbvmcm"
        "hlsrwocplsiarlneumnuszbpcnzhwgnnacljcfeeqxhyzdpeqvtaeginolqasryjrqalzbmfixxluptzcvyjje"
        "thrmduvexirrbubtkjbvlpyfmmsbwrdxkwtmpxuvskynwukscubrqberfrohcv"
    ),
    (
        "pbhtvthettcalymdulmwqdlaueoncapmivpqxrkwxftgfdieswqorpeioemdbyeottaaqykgusiytxyxcdasll"
        "sxsbghdxmltqlljyhwepujhfwwbrrnoldkffucjteyppxjekmnqisdpscvtjwsluqfmjiuccceajrfljnckacd"
        "cyjaxatmvwhmdcchbjcstcqojfndazizyiaibgmxjrsqdtrfqewexbdqydkewtkjnucangkozhjzzhbyswyaet"
        "refvqmhehegkipihtnxrnslunhilgguldgohhjpywioiyvlaeijsgxhzdwtppyxqfunacgwdrfbacclfdnjjuc"
        "lwgnczrohzbvokvddjggevecbxrdtjzzecowrybrgkglklgsxsqqpmvqjmpujwicwwtnzeqbtltrhmscviynph"
        "rrbjomupuftxkztahusxqttoqfsbmfccuutmtjbxfpxychlprtusjtprvloiwxbaxrclocroawtyqrqpkneacg"
        "wlcfhmojnyqckwuvyjtqnjulbxkauqlglbjgezpzepxxfprjnejzbrbhqvpcrnfqulqsygkgzrtltspneflnbg"
        "toxjrsntxoonruzpiflkicnjxrzptlfhkdnxgyurpdcbnmtithjgefnctuifcevijjgxisoedsskmrlebkyspd"
        "lhomtkinvpmaxcwdfhruhsjicbngvuprexnjqsuipwkcxspyxebsjiufozlxsf"
    ),
    (
        "tmnofufaswjqxgtgfikeynglcleewqeildlrxpvnbzzfhvxctvkezsizatjpyylxofxzqirqtbmolczugnwfzr"
        "yubpplgxtnxmwhuplmsnhuvpaglnmjwgczwvqituuwoptnwuicspomvabjfwwxigvoylxikvnoxclvsvllzbst"
        "lwdzpflpesnmnphkxgbbefugkjiljmibzyhsrhzjqampwxbbmqyxflxiddtapreugpapjgdcamddpazkiqscmd"
        "aexqrxxikmvorknolxrazllhydynlykfmomatgsvnzutqqitlhcgbtecnfvkxyplbtqfpqxqsdmoeozuyziqqj"
        "usaiqptzyqivxevmyljlmkxolnwotfcdxgpwddzvkjrzdtakpdcjfbjutlxvubhymgtgworvhtcrqkydokmiic"
        "ytcoyadoqvwrbdvaaytomblkgmrbvkorxuvuekhmcxtidikqmtqqjuvgdnfoggzfwbbhyiapwxvitmpzjfkkia"
        "cclhllcyfyfivgmakjvwiyilnamdjviqpzzljijmazdtpvfkzzqwcosrccefejvucrajvgsdfmtwsmafzsphpa"
        "bwagogrmgmedfhythkrbgcmgwiifpepdauzvzsudytbglakwjdvmuhbtxmdlgzqngufgsexryvsognovsnbrdm"
        "bxgzgqehzqcvcfbqeznqdoldjikbrvwzyhubipxcbznkcvnlktlmqxtqpwdbbw"
    ),
    (
        "sueqlxtargptilfhfwdcvfbewyqmgvuhefcmitjpqwknqmettwqmhgkszucrnwnxlnjeudtpepklpzkhcxstag"
        "huzvykxqocjgsdusnpujtjfeshwhfmjroxouvvqdejyjsinwcmucgluyuzvqcrszwnbcqpnbuxvyvxldlrqecy"
        "cyohpmulguywwrjcqerqiazhghmwinthjbuvoipgnhqdyuaiattijqzihdghzlehzcilhujhscpuppdotiqcyd"
        "qwjisjvkhtvualxdrypdbjpldvkaebrvpilmoilkpfvvkttxasjatcirjznntituxwvnmhayeckjhtoaejcnkg"
        "otysmyjewzqlqkmmgfutpuwrnvdfdcamanecphrnwosijtowzomhhluguqauwfujopedkvenblzzwisrqxdfoz"
        "tkkljouiejlioufhcrheuujawqmxjlluakawpetpdaxqqcaizvwzhnytncjyxsynsegjtwlindylonojxwcfro"
        "eeiqrouycguwgtnthidrhcztpvvewuayxwwrjcignlnpfvncfwokvgamoecridvaptzrprutcmhsrjtbfgnfar"
        "ysgpjcfenyonefehsbyjqwkijgosjhvwxzcwsheulxqudrqbitqpgufisgxcvbrffgkiyzghzdcxtvjfhankpa"
        "lkkoamgsubfqxddvwiupuofycrmyqerzbweodhprsnmspapjvzpmohmbkijroz"
    ),
    (
        "vhxpeznjfrcwyswvxrwazkvjxkunixmudldkkjgrjrwbqostdbaonkmxchumktykulyyqecwoohmgkmqtuqydu"
        "cgcylkdugauzqldpalqhtyozoldpmquhfqyzxqxhswyvsbhckshilzkaqdvxcuirdybrjwfwocegpgqzasyjkm"
        "jwrrxngtpmqyiyhynbpbvycrdcbmvzwftkyimtcutvgnhevscqwrnbnvqgfmaztcigmiqmzhbwqkjpleermdbm"
        "yotgkmhqokyeknloaepabcrtvxnfbsqpqkpqljpkgdwqbpkrpgnxouyhcsxazgjvwihoznjwsbtxufxcihghww"
        "nxhljodeywuokwygorgnrcpqecyyhdxnypxgblyprbrapkxpkcjtiphpiezfbhkqmhxzxtmvovoqssyhzqtost"
        "xhtvcwyetucmxsfczzaowcbsqxlvswztcqrqdnsqetrinsqipbhsgwubfnejrwhwbyahcleifbfvbthedusbef"
        "vfhihsxijurrlandabevtipeimoorhaxqimsplpzxitkumgtxpezzjxvmgephxdutvjllgimnhphonbcyrfntr"
        "zvdkngzfqtzrzebcggptzmwkymgdpfeivullhzoqrzktceeqiwvhyamjkhvkpikieerojzigylgiejqsynqvmw"
        "dezlrkgapkvwdvomqulmeadppipwcmuegeihffqkxxzfwybgpojytvzzswfawr"
    ),
    (
        "ixpkdqwocicgzcarndasnegozvshxsoquqoemdzecgbeckejhdpzptojpmbvgakalminrvyqygtrxoasskmjzy"
        "qonqgbjayusqpluakexoibnlktzxyivwrxvxvtotbnbqmxbjgzuzrzksmicxhzfoftpjakcskozlkhzectlzvd"
        "ezblxyespmxtrtowjdzzkiohebrhqpfbwojbtecaqhvqpqqfxxtiehnncrbrgykxjjajanxrctamzthwfmyvam"
        "czexlertxzycdsgpauexfwwcuamjgsncinddvcmjoykpvmfloqvptpsnogojicmlygtvgffqoyzkwrjxtjufal"
        "fichgpvrnexwnlgxnmohaxpzqyrcdntltmijbkcaxzgmwmijtmfwnfedihjfzzzbqnemtozymeeiotwykqorbs"
        "bmkmuypguugnfalywciyjkdaicapgmzrmpsxpfkuvfsivpcgxcyqtjbzpgkzlwvfrmakortuoxhyjkuawkkecr"
        "mapzzajoaitvrutbhphvanuirvmbfzhewwcnokyvsknmzwstlxyyicmscyczwcotnayowjqjdstkpquobriday"
        "chqbigcgdfjpkefdseupllfobwmavfrdafyfhzbsengmvzinnxhgwxqnfwukygdevlhhuyeurgaoktnrhhelbw"
        "tmsefcikfzanwgycnexjmmjbdlybgxkdguiswzfksifgveynmbdyxgmfanfttn"
    ),
    (
        "tfcqwrvhrytzgzadhrlueoknkqscfcgdknrrcwhenafvvzrnurzousdxuddwxlmgtcvazicuhhqpgyommceoum"
        "ckjwpaernntgmhfdmglfzhkbexcudjwlrlgcspxzfqcqfevnynxbflfajelcwffycuooaegjvpfrfdezppucqd"
        "zibrnfkdsmnckwnuryzzuupfjfsbkmotggjddxztilwfyhmvjwvslosfiofqpvpmxhxnrmutqznhssusueourm"
        "zhyiyhbpsmhpgcgtsjrklsjwdfzexrajvmtzrkgduywhumarkfbhrlksvoazelnxrshwugkokvabvkpwqgjour"
        "lkojfblpmmuxnwwqolyiybulbpxgqdwqnanednwzeaqmmlryjypecbtwwzfgffnqrwywxdltjnzamgngpfglqu"
        "kehfdhavhlacrvdbzalmceaipzgyxsdqwkvnfsrkgxoeasmidghrfwnewivgyzulgaftodfuxuubxbeeyjdgdr"
        "wuwnutflotxxhwmhwihrilgxcakuvzirlvdugxrcvdmpkcvshnfpqaunsdmwescckmozdsdtyswzctfutobkhk"
        "pnrjhoslxubweghlfjpgktpblasfnsidqmjdkgpzfjppbwzvrjudptfjqsxgsxurxgxqraunmfertruiwnowwc"
        "nparespordbzcoavocecygnkmuoyqolsvvmhxqozcwmgfnrmaijpsoikhhzfqz"
    ),
    (
        "ycdfawqbganngifiqginmknsonjizzeppjfgpdzcsfncqyzegepxczrgmoraptlwjorcgcnotcsttahcejmfep"
        "yqpmxsyqbbtdwgjbhmmvpdhvjuqtvmtlcalhqzyycceqkmjymgjxgswljpszsahcnkouzryjhooznaiwyncjur"
        "hfmtbjkuwchxrbhcxynfclaziwrabdhugsvxxpbxhbgkguexkwvngkfwqbwzanwseyhxbeejprrfgwptovfrdz"
        "ksexscvdchknpsohugtgtiaqqkhqzpbcgcpsbxqyrrojvvdfjuojwqqubeuqkietusfpqahpetfrzpgkndvvml"
        "gajmmagvuqgujhjauzhxswaegimzbtvlzsztuwcrltsgwqzghfeamdvithfrvcntuvxknvkemnfreeubdmbtex"
        "wxjrmlyircuhihmocyyadxauwfhpcvmtndqfgdphxnreriacmlqqopdvitwnpybokpbuprvmyelrxhfvathqjc"
        "omysbcftmvbasdkkfjiimxyvcbwwdjbsqfamegtyvltrvdqgwekvqejceugavjgdztmdcjaughyxshvgmtlmyn"
        "qberigkbayywchusuztneuxcthctgabgdmagdlokzsyyiuflllnajfqfgjleuenasbgnygfaebplxgmniqguca"
        "mmqqeudxuamriowtjjjbppbebfubtzgskjxawkuzvnwborjtchuadrwwoqiyua"
    ),
)


def levenshtein_distance(s1: str, s2: str) -> int:
    short_s, long_s = (s1, s2) if len(s1) <= len(s2) else (s2, s1)
    m = len(short_s)
    n = len(long_s)
    if m == 0:
        return n

    row = list(range(m + 1))
    for i, ci in enumerate(long_s):
        prev_diag = row[0]
        left = i + 1
        row[0] = left
        for j, cj in enumerate(short_s):
            up = row[j + 1]
            sub = prev_diag if cj == ci else prev_diag + 1
            del_ins = (up if up < left else left) + 1
            cell = del_ins if del_ins < sub else sub
            row[j + 1] = cell
            prev_diag = up
            left = cell
    return row[m]


def main() -> None:
    try:
        raw = int(sys.argv[1]) if len(sys.argv) > 1 else 72
    except ValueError:
        raw = 72
    count = max(2, min(72, raw))
    dists = [
        levenshtein_distance(CORPUS[i], CORPUS[j])
        for i in range(count)
        for j in range(i + 1, count)
    ]
    print(sum(dists))


if __name__ == "__main__":
    main()
