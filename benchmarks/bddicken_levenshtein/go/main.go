// bddicken_levenshtein - Exact Go reference matching https://github.com/bddicken/languages/tree/main/levenshtein
//
// Single-row Wagner-Fischer O(min(m, n)) levenshteinDistance() + all-pairs distances() over the 72-word corpus.
// Usage: bddicken_levenshtein [N] (default N = 72 -> 554324)
package main

import (
	"fmt"
	"os"
	"strconv"
)

var corpus = [72]string{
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
	"mnxbckfjquwhduywetdftfqrcfgzbxmcsdlsppweuouhftvjcsmnbsdvuqtfvcjbxmcnbkaoqwerpweiur" +
		"igjhdfjbmsbjgqiuyeiruyoisbnsvuyfguweygrhoaiosjdkjhfbsjhdvfkqjnoi",
	"gaywgeudgaewytfvajsdvfjahsdvfjhsdfjhgsfjhqowiueryiuweytruiyytfyqvhgvzxncbsidfjdfls" +
		"dfpwoeiriuwheuyfvydtvqyuygbhskdjfbkajbuywgduywegfvsnmwehriygwuerygwerdfjhsdfsdkfhb" +
		"sjdhfjuavufywefhuwlihfoqwehqrwheiruyuyqgruwieqrhsdjhfbjwhvdfisdufhikquhweifgbwfisd" +
		"hfksjdhfiwuh",
	"ASDFHWERFIWSHHSDFJWERPWFOAHDSDFXMCVNWMERKJQEOQIWRUQIHJSBFSDFKJSDFOWIERIOU",
	"werkjhiauwryisydgcfkjsdfkjsjdhfguiyqgtfsdfSDGFDSFGwsrhqwigdeyiwefDFBdkqedfgdFHGHKJ" +
		"iFHTYRGFsefjhwhsgdfjhhjsdfDWEfsdfWEFfbgFGjYuioIOpvbnVBNSDFadfsSDFwegsdgfAWFDFGDFgh" +
		"jTyIGHJREGFsddqwdsdfweaWQAZZSDGgnlpHmHJMgkOYUTDFGSFSDFSDFDHGDFGSDFDGRFjhbjshdgfjhg" +
		"sdfSDGDFG",
	"kjsdfkhgwieyfguwsyefgsdfSDFGJSDAKFDSAFIRFYUDSFHSBVXCVBNMSDKFJWOYSDFHKADSDnfsdfjbjs" +
		"hdbfkwjbfksdbfhwbkyguygyfshbcdmnxbvcmnsdkfsdfsdflspflwoekorwueiruygwuygjshbvnbvzcj" +
		"suhfdiuhsdfghkwjhdfiwegfjdhsgfbksjhfksdhgfhsdhfghfgfgfsjdjfhkwjehoueuq",
	"abcdefghijklmnopqrstuvwxyz",
	"thistringisnottoolong",
	"howcanwemakeabetterstringforcomparing",
	"absfeiihdkkeiurmnslkspoiqwrjlnjna",
	"jsfjlqpowiuewriugbsdmfasgdfqsfwwiewurmxbcaslkdjp",
	"qwerdsdftffygfuhbuhiok",
	"sfhdgafsdhafsdjaweqwueytuqwyefgagsdgfasdfajfgsieufowerpoafposdfmnxbcvjlkhhgdfkjasf" +
		"guysdfuayfgjhvf",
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
	"ciladucljdamhnafrxyabwuihrusmthypjxormffegjwxioyztsdwqemzjdfpsbstscxpqfgliqtoezeho" +
		"pjtzbekjvfghqxotwmpzoclmnwrmneiychsxxmgbaqnkywzuedcxsdrlqikzqlsrtlfmpkfqufpsbtpoke" +
		"cnyzfszcwlmwvxlsfasnnczokjvwkiveolmazdfpeqolyrxwmtypjehhmcvqdqemtyejtmsklrzfjtrrgi" +
		"kmxysresklrfrnajbrvnervinidqyzyhskidcbznfbqceuqzjtqblchbiksucagzdgfecifkuzicqudruy" +
		"vqfvgpphdgbgpnqnezgnytnfzkukrixzhcrcqqsudhjepbubovjyzzuldkdhtdxdbosobyhwwoznxlkhvf" +
		"ehkcgbgayvfgnknpvjnkacsgrqibtstmdfhlsxtxxajxkfxuyazuhdcrtgcqwpxepyhbwvagvapjieblzc" +
		"ndfvccqfowcywzfjcvntcojgvnfdjlaildwdspavuuapzuogrhbbbxirslwoangzaazoxpifzonsxcxpyi" +
		"yychflrngbptxpbkoylbyxmpbnflomqjseshsnkiagpeoozqaciokvoylidkxbmsggbwvwsiftpxonegke" +
		"hedndqklwqlrniynpsxqelgojeumiqzwpsbkxqyxucilxknsemdsqyzrnxunkfzddixoqypczwqyptzsan" +
		"hpmukuakvsnm",
	"pcphdqvsypkrtdrapqgtqjmvglkhmagqicdybzkypoqizspklamubzprzlvtmxchmffbbzyjcwouilyjbg" +
		"yjntfoydqynskkasmgeyvgnftvuafygmkawjtnxobtqrfqlbfwxvcywriyqzbajprwppetwhittxosgbsz" +
		"jkyhzgikbvqxqjjzewamuytlhvcgieiplubnpytlyufgvcsnjqrrcoerfstuufhhnavguvidfhcgegwobh" +
		"qlwoygkqsybdexebxulsjaaytvoqczcbmgttrdzmxwcghnhvctglxdlyijvntmllpsxqondgedvqoxjrnu" +
		"ojxpjkzpqbzdtqmodcvfgwlrfsrvbcrsbbczmdfrckwayketmbonwuiyycdcarisadqfzqnndgczebayus" +
		"ocliunyvafzbbajpituggnunjyavmbwrtdzuhtwruaaopqtexttswganmeygnllslydgxvvucaduzlwcvu" +
		"nxcviylczdxvamgqhizamqieamelxxwqdsxbhuxbonaxdqzwfhscfbbyiuyjrxljojbcpqulyyuwsaxlsl" +
		"ndurxpqnwkmiurlxomabifjbvmcmhlsrwocplsiarlneumnuszbpcnzhwgnnacljcfeeqxhyzdpeqvtaeg" +
		"inolqasryjrqalzbmfixxluptzcvyjjethrmduvexirrbubtkjbvlpyfmmsbwrdxkwtmpxuvskynwukscu" +
		"brqberfrohcv",
	"pbhtvthettcalymdulmwqdlaueoncapmivpqxrkwxftgfdieswqorpeioemdbyeottaaqykgusiytxyxcd" +
		"asllsxsbghdxmltqlljyhwepujhfwwbrrnoldkffucjteyppxjekmnqisdpscvtjwsluqfmjiuccceajrf" +
		"ljnckacdcyjaxatmvwhmdcchbjcstcqojfndazizyiaibgmxjrsqdtrfqewexbdqydkewtkjnucangkozh" +
		"jzzhbyswyaetrefvqmhehegkipihtnxrnslunhilgguldgohhjpywioiyvlaeijsgxhzdwtppyxqfunacg" +
		"wdrfbacclfdnjjuclwgnczrohzbvokvddjggevecbxrdtjzzecowrybrgkglklgsxsqqpmvqjmpujwicww" +
		"tnzeqbtltrhmscviynphrrbjomupuftxkztahusxqttoqfsbmfccuutmtjbxfpxychlprtusjtprvloiwx" +
		"baxrclocroawtyqrqpkneacgwlcfhmojnyqckwuvyjtqnjulbxkauqlglbjgezpzepxxfprjnejzbrbhqv" +
		"pcrnfqulqsygkgzrtltspneflnbgtoxjrsntxoonruzpiflkicnjxrzptlfhkdnxgyurpdcbnmtithjgef" +
		"nctuifcevijjgxisoedsskmrlebkyspdlhomtkinvpmaxcwdfhruhsjicbngvuprexnjqsuipwkcxspyxe" +
		"bsjiufozlxsf",
	"tmnofufaswjqxgtgfikeynglcleewqeildlrxpvnbzzfhvxctvkezsizatjpyylxofxzqirqtbmolczugn" +
		"wfzryubpplgxtnxmwhuplmsnhuvpaglnmjwgczwvqituuwoptnwuicspomvabjfwwxigvoylxikvnoxclv" +
		"svllzbstlwdzpflpesnmnphkxgbbefugkjiljmibzyhsrhzjqampwxbbmqyxflxiddtapreugpapjgdcam" +
		"ddpazkiqscmdaexqrxxikmvorknolxrazllhydynlykfmomatgsvnzutqqitlhcgbtecnfvkxyplbtqfpq" +
		"xqsdmoeozuyziqqjusaiqptzyqivxevmyljlmkxolnwotfcdxgpwddzvkjrzdtakpdcjfbjutlxvubhymg" +
		"tgworvhtcrqkydokmiicytcoyadoqvwrbdvaaytomblkgmrbvkorxuvuekhmcxtidikqmtqqjuvgdnfogg" +
		"zfwbbhyiapwxvitmpzjfkkiacclhllcyfyfivgmakjvwiyilnamdjviqpzzljijmazdtpvfkzzqwcosrcc" +
		"efejvucrajvgsdfmtwsmafzsphpabwagogrmgmedfhythkrbgcmgwiifpepdauzvzsudytbglakwjdvmuh" +
		"btxmdlgzqngufgsexryvsognovsnbrdmbxgzgqehzqcvcfbqeznqdoldjikbrvwzyhubipxcbznkcvnlkt" +
		"lmqxtqpwdbbw",
	"sueqlxtargptilfhfwdcvfbewyqmgvuhefcmitjpqwknqmettwqmhgkszucrnwnxlnjeudtpepklpzkhcx" +
		"staghuzvykxqocjgsdusnpujtjfeshwhfmjroxouvvqdejyjsinwcmucgluyuzvqcrszwnbcqpnbuxvyvx" +
		"ldlrqecycyohpmulguywwrjcqerqiazhghmwinthjbuvoipgnhqdyuaiattijqzihdghzlehzcilhujhsc" +
		"puppdotiqcydqwjisjvkhtvualxdrypdbjpldvkaebrvpilmoilkpfvvkttxasjatcirjznntituxwvnmh" +
		"ayeckjhtoaejcnkgotysmyjewzqlqkmmgfutpuwrnvdfdcamanecphrnwosijtowzomhhluguqauwfujop" +
		"edkvenblzzwisrqxdfoztkkljouiejlioufhcrheuujawqmxjlluakawpetpdaxqqcaizvwzhnytncjyxs" +
		"ynsegjtwlindylonojxwcfroeeiqrouycguwgtnthidrhcztpvvewuayxwwrjcignlnpfvncfwokvgamoe" +
		"cridvaptzrprutcmhsrjtbfgnfarysgpjcfenyonefehsbyjqwkijgosjhvwxzcwsheulxqudrqbitqpgu" +
		"fisgxcvbrffgkiyzghzdcxtvjfhankpalkkoamgsubfqxddvwiupuofycrmyqerzbweodhprsnmspapjvz" +
		"pmohmbkijroz",
	"vhxpeznjfrcwyswvxrwazkvjxkunixmudldkkjgrjrwbqostdbaonkmxchumktykulyyqecwoohmgkmqtu" +
		"qyducgcylkdugauzqldpalqhtyozoldpmquhfqyzxqxhswyvsbhckshilzkaqdvxcuirdybrjwfwocegpg" +
		"qzasyjkmjwrrxngtpmqyiyhynbpbvycrdcbmvzwftkyimtcutvgnhevscqwrnbnvqgfmaztcigmiqmzhbw" +
		"qkjpleermdbmyotgkmhqokyeknloaepabcrtvxnfbsqpqkpqljpkgdwqbpkrpgnxouyhcsxazgjvwihozn" +
		"jwsbtxufxcihghwwnxhljodeywuokwygorgnrcpqecyyhdxnypxgblyprbrapkxpkcjtiphpiezfbhkqmh" +
		"xzxtmvovoqssyhzqtostxhtvcwyetucmxsfczzaowcbsqxlvswztcqrqdnsqetrinsqipbhsgwubfnejrw" +
		"hwbyahcleifbfvbthedusbefvfhihsxijurrlandabevtipeimoorhaxqimsplpzxitkumgtxpezzjxvmg" +
		"ephxdutvjllgimnhphonbcyrfntrzvdkngzfqtzrzebcggptzmwkymgdpfeivullhzoqrzktceeqiwvhya" +
		"mjkhvkpikieerojzigylgiejqsynqvmwdezlrkgapkvwdvomqulmeadppipwcmuegeihffqkxxzfwybgpo" +
		"jytvzzswfawr",
	"ixpkdqwocicgzcarndasnegozvshxsoquqoemdzecgbeckejhdpzptojpmbvgakalminrvyqygtrxoassk" +
		"mjzyqonqgbjayusqpluakexoibnlktzxyivwrxvxvtotbnbqmxbjgzuzrzksmicxhzfoftpjakcskozlkh" +
		"zectlzvdezblxyespmxtrtowjdzzkiohebrhqpfbwojbtecaqhvqpqqfxxtiehnncrbrgykxjjajanxrct" +
		"amzthwfmyvamczexlertxzycdsgpauexfwwcuamjgsncinddvcmjoykpvmfloqvptpsnogojicmlygtvgf" +
		"fqoyzkwrjxtjufalfichgpvrnexwnlgxnmohaxpzqyrcdntltmijbkcaxzgmwmijtmfwnfedihjfzzzbqn" +
		"emtozymeeiotwykqorbsbmkmuypguugnfalywciyjkdaicapgmzrmpsxpfkuvfsivpcgxcyqtjbzpgkzlw" +
		"vfrmakortuoxhyjkuawkkecrmapzzajoaitvrutbhphvanuirvmbfzhewwcnokyvsknmzwstlxyyicmscy" +
		"czwcotnayowjqjdstkpquobridaychqbigcgdfjpkefdseupllfobwmavfrdafyfhzbsengmvzinnxhgwx" +
		"qnfwukygdevlhhuyeurgaoktnrhhelbwtmsefcikfzanwgycnexjmmjbdlybgxkdguiswzfksifgveynmb" +
		"dyxgmfanfttn",
	"tfcqwrvhrytzgzadhrlueoknkqscfcgdknrrcwhenafvvzrnurzousdxuddwxlmgtcvazicuhhqpgyommc" +
		"eoumckjwpaernntgmhfdmglfzhkbexcudjwlrlgcspxzfqcqfevnynxbflfajelcwffycuooaegjvpfrfd" +
		"ezppucqdzibrnfkdsmnckwnuryzzuupfjfsbkmotggjddxztilwfyhmvjwvslosfiofqpvpmxhxnrmutqz" +
		"nhssusueourmzhyiyhbpsmhpgcgtsjrklsjwdfzexrajvmtzrkgduywhumarkfbhrlksvoazelnxrshwug" +
		"kokvabvkpwqgjourlkojfblpmmuxnwwqolyiybulbpxgqdwqnanednwzeaqmmlryjypecbtwwzfgffnqrw" +
		"ywxdltjnzamgngpfglqukehfdhavhlacrvdbzalmceaipzgyxsdqwkvnfsrkgxoeasmidghrfwnewivgyz" +
		"ulgaftodfuxuubxbeeyjdgdrwuwnutflotxxhwmhwihrilgxcakuvzirlvdugxrcvdmpkcvshnfpqaunsd" +
		"mwescckmozdsdtyswzctfutobkhkpnrjhoslxubweghlfjpgktpblasfnsidqmjdkgpzfjppbwzvrjudpt" +
		"fjqsxgsxurxgxqraunmfertruiwnowwcnparespordbzcoavocecygnkmuoyqolsvvmhxqozcwmgfnrmai" +
		"jpsoikhhzfqz",
	"ycdfawqbganngifiqginmknsonjizzeppjfgpdzcsfncqyzegepxczrgmoraptlwjorcgcnotcsttahcej" +
		"mfepyqpmxsyqbbtdwgjbhmmvpdhvjuqtvmtlcalhqzyycceqkmjymgjxgswljpszsahcnkouzryjhoozna" +
		"iwyncjurhfmtbjkuwchxrbhcxynfclaziwrabdhugsvxxpbxhbgkguexkwvngkfwqbwzanwseyhxbeejpr" +
		"rfgwptovfrdzksexscvdchknpsohugtgtiaqqkhqzpbcgcpsbxqyrrojvvdfjuojwqqubeuqkietusfpqa" +
		"hpetfrzpgkndvvmlgajmmagvuqgujhjauzhxswaegimzbtvlzsztuwcrltsgwqzghfeamdvithfrvcntuv" +
		"xknvkemnfreeubdmbtexwxjrmlyircuhihmocyyadxauwfhpcvmtndqfgdphxnreriacmlqqopdvitwnpy" +
		"bokpbuprvmyelrxhfvathqjcomysbcftmvbasdkkfjiimxyvcbwwdjbsqfamegtyvltrvdqgwekvqejceu" +
		"gavjgdztmdcjaughyxshvgmtlmynqberigkbayywchusuztneuxcthctgabgdmagdlokzsyyiuflllnajf" +
		"qfgjleuenasbgnygfaebplxgmniqgucammqqeudxuamriowtjjjbppbebfubtzgskjxawkuzvnwborjtch" +
		"uadrwwoqiyua",
}

//go:noinline
func levenshteinDistance(s1, s2 string) int {
	shortS, longS := s1, s2
	if len(s1) > len(s2) {
		shortS, longS = s2, s1
	}
	m := len(shortS)
	n := len(longS)
	if m == 0 {
		return n
	}

	row := make([]int, m+1)
	for j := 0; j <= m; j++ {
		row[j] = j
	}

	for i := 0; i < n; i++ {
		ci := longS[i]
		prevDiag := row[0]
		left := i + 1
		row[0] = left
		for j := 0; j < m; j++ {
			up := row[j+1]
			sub := prevDiag
			if shortS[j] != ci {
				sub++
			}
			delIns := left
			if up < delIns {
				delIns = up
			}
			delIns++
			cell := sub
			if delIns < cell {
				cell = delIns
			}
			row[j+1] = cell
			prevDiag = up
			left = cell
		}
	}
	return row[m]
}

func main() {
	count := 72
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			count = v
		}
	}
	if count < 2 {
		count = 2
	}
	if count > 72 {
		count = 72
	}

	dists := make([]int64, 0, (count*(count-1))/2)
	for i := 0; i < count; i++ {
		for j := i + 1; j < count; j++ {
			dists = append(dists, int64(levenshteinDistance(corpus[i], corpus[j])))
		}
	}

	var sum int64
	for _, d := range dists {
		sum += d
	}
	fmt.Printf("%d\n", sum)
}
