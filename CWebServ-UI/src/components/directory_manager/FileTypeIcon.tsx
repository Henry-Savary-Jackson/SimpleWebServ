import { FileIcon, defaultStyles } from 'react-file-icon';

export default function FileTypeIcon({mimetype}:{mimetype:string}){


    const  pattern = /\w+\/(\w+)/gm
    let ext = undefined;
    let match = pattern.exec(mimetype)

    if (match && match.length > 1){
        ext =match[1]
        console.log(match)
    }else{
        ext = ""
        console.log(ext)
    }


    return <div className='icon'><FileIcon   extension={ext} style={{width:"9px", height:"11px"}} {...defaultStyles[ext]} /></div>;
}
