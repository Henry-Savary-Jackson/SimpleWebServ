import { useContext } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider"
import { Button } from "react-bootstrap"
import { deleteFile, webroot } from "../../utils/RequestUtils"
import useFileTree from "../../hooks/useFileTree"


export default function RemoveFileButton({ filePath }) {
    const {  deleteFile:del  } = useFileTree()
    const path_str = `${webroot}/${filePath.join("/")}`

    return <Button onClick={async (e) => {
        e.stopPropagation()
        await  deleteFile(path_str);
        del(filePath)
    }}>X</Button>

}
