import unicodeToGB2312Tab from './unicodeToGB2312Tab';
import {Buffer} from 'buffer/';
const cache = [];

// 获取单个中文的点阵数组
function getOneChineseArr(str) {
    if (cache[str]){
        return cache[str];
    }
    const canvas = document.createElement('canvas');
    const ctx = canvas.getContext('2d');

    canvas.width = 16;
    canvas.height = 16;
    ctx.clearRect(0,0,16,16);
    ctx.font = "16px SimSun";
    ctx.fillStyle = "#ffffff";
    ctx.fillText(str, 0, 14);
    let data = ctx.getImageData(0, 0, 16, 16)
    data = data.data.filter((item, index) => index%4 === 0)
    // let ret = '';
    // for (let i = 0; i < 16; i++){
    //     ret += `${i%8}| `
    //     for (let j = 0; j < 16; j++){
    //         data[i*16 + j] ? ret += '* ' : ret += '  ';
    //     }
    //     ret += '\n'
    // }
    // console.log(ret)
    // let ret1 = '';
    let arr = [];
    // for (let i = 0; i < 32; i++){
    //     let row = i % 16;
    //     let col = i >= 16 ? 1 : 0;
    //     for (let j = 0; j < 8; j++){
    //         arr[i] |= data[col*8*16 + j * 16 + row] ? (1 << (7 - j)) : 0;
    //     }
    // }
    for (let i = 0; i < 32; i++){
        let row = i % 16;
        let col = i >= 16 ? 1 : 0;
        for (let j = 0; j < 8; j++){
            arr[i] |= data[i*8 + j] ? (1 << (7 - j)) : 0;
        }
    }
    cache[str] = arr;
    return arr;
}
// 编码gb2312
function encodeToGb2312(str){
    var strOut="";
    var c = str.charAt(0); 
    var code = str.charCodeAt(0);
    if(c==" ") strOut +="+";
    else{
        for(let i = 0 ; i < unicodeToGB2312Tab.length ; i++)
        {
            if(code == unicodeToGB2312Tab[i])
            {
                strOut += unicodeToGB2312Tab[i + 1].toString(16).toLocaleUpperCase();
                return strOut
            }
        }
        strOut += str.charCodeAt(i).toString(16);
    }
    return strOut;
}


// 解码gb2312
function decodeFromGb2312(str){
    var strOut = '';
    for (var i=0;i<str.length; i++){
        var c = str.charAt(i);
        // +是空格
        if (c == '+'){
            strOut += ' ';
        }
        // a,b,c,1,2等，非%开头的，直接返回本身
        else if (c != '%'){
            strOut += c;
        }
        // %开头
        else{
            i++;
            var nextC = str.charAt(i);
            // 数字，则不是汉字
            if (!isNaN(parseInt(nextC))){
                i++;
                strOut += decodeURIComponent(c+nextC+str.charAt(i));
            }
            else{
                var x = new String();
                try
                {
                var code = str.substr(i,2)+str.substr(i+3,2);
                i = i + 4;
                
                var index = -1;
                while ((index = gb2312Code.indexOf(code,index+1)) != -1){
                    if (index%4 == 0){
                        strOut += String.fromCharCode(index/4+19968);
                        break;
                    }
                }
                }catch(e){}
            }
        }
    }
    return strOut;
    }

// 获取中文字符串的生成代码
function getChineseCode(str){
    let font = {};
    let item = [];
    let len =0;
    for (let i=0; i<str.length; i++) {    
        if (str.charCodeAt(i)>127) {     //中文
            let unicode = '0x' + str.charCodeAt(i).toString(16);
            let utf_8 = Buffer.from(str[i],'utf-8')
            console.log('utf_8===',utf_8)
            let utf_8_str = "0x";
            for(let k=0; k<utf_8.length; k++) {
                utf_8_str += utf_8[k].toString(16);
            }
            utf_8 = utf_8_str;
            let gb2312 = '0x' + encodeToGb2312(str[i]).replace(/\%/g,'');
            let bitmap = '';
            let buf1 = getOneChineseArr(str[i]);
            for(let j = 0;j < buf1.length;j++){
                let hexCode = buf1[j].toString(16);
                if(hexCode.length < 2){
                    hexCode = '0x0' +hexCode;
                }else{
                    hexCode = '0x' +hexCode;
                }
                if(j < buf1.length-1){
                    hexCode = hexCode + ',';
                }
                bitmap = bitmap + hexCode;
            }
            let indexCode = `{${unicode},${utf_8},${gb2312},{${bitmap}}}`
            item.push(indexCode);
            len++;
         }   
     }
     font["item"] = item;
     font["length"] = len;
     return font;
}



export {
    getOneChineseArr,
    getChineseCode,
    encodeToGb2312,
    decodeFromGb2312
};
